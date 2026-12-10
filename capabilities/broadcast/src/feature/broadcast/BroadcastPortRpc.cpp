#include "feature/broadcast/BroadcastPortRpc.h"

#include "mesh/l4/shared/InboundReply.h"

#include "amp/L3/ChannelSession.h"
#include "amp/link/AmpGuest.h"
#include "amp/link/AmpRuntime.h"
#include "amp/link/Types.h"

#include <utility>

#include "common/PbrCompat.h"
#include "common/MeshAlias.h"

namespace pbr {

namespace {

using Clock = std::chrono::steady_clock;

Error WithDetail(const Error& base, const std::string& detail) {
  Error out = base;
  if (!detail.empty()) {
    out.message += ": " + detail;
  }
  return out;
}

} // namespace

pp::amp::ChannelPolicy BroadcastRpcOpenPolicy() {
  return pp::amp::ControlJsonChannelPolicy();
}

pp::amp::ChannelPolicy BroadcastRpcInboundPolicy() {
  return mesh::InboundReplyPolicy(pp::amp::ControlJsonChannelPolicy());
}

namespace {

/** The mesh's port: an open reaches the peer (dial, punch, relay circuit), then opens by its PeerId. */
class MeshPortAdapter final : public BroadcastPort {
public:
  explicit MeshPortAdapter(std::shared_ptr<mesh::MeshPort> port) : port_(std::move(port)) {}

  bool Serve(pp::amp::ProtocolPort::Inbound on_inbound) override { return port_->Serve(std::move(on_inbound)); }
  void StopServing() override { port_->StopServing(); }
  void Open(const std::string& peer_id, const std::chrono::milliseconds within, pp::amp::PortHandlers handlers,
            mesh::MeshPortOpenCb done) override {
    port_->Open(peer_id, within, std::move(handlers), std::move(done));
  }
  bool CanReach(const std::string& peer_id) const override {
    return !peer_id.empty() &&
           (port_->IsReachable(peer_id) || port_->IsConnected(peer_id) || port_->HasEndpoint(peer_id));
  }
  std::optional<pp::amp::AmpGuest> Guest() const override { return port_->Guest(); }

private:
  std::shared_ptr<mesh::MeshPort> port_;
};

mesh::PeerLinkKind KindOf(const pp::amp::AmpRuntime& runtime, const pp::amp::LinkHandle link) {
  const std::optional<pp::amp::LinkSnapshotEx> snapshot = runtime.SnapshotOf(link);
  if (!snapshot) {
    return mesh::PeerLinkKind::Unknown;
  }
  switch (snapshot->path_kind) {
    case pp::amp::LinkPathKind::Direct:
      return mesh::PeerLinkKind::Direct;
    case pp::amp::LinkPathKind::Punched:
      return mesh::PeerLinkKind::Punched;
    case pp::amp::LinkPathKind::Carrier:
      return mesh::PeerLinkKind::Relayed;
  }
  return mesh::PeerLinkKind::Unknown;
}

/** Amp's port, with no reach: the peer's Connected link, or a dial of its registered addresses. */
class AmpPortAdapter final : public BroadcastPort {
public:
  AmpPortAdapter(pp::amp::AmpRuntime& runtime, std::shared_ptr<pp::amp::ProtocolPort> port)
      : runtime_(runtime), port_(std::move(port)) {}

  bool Serve(pp::amp::ProtocolPort::Inbound on_inbound) override { return port_->Serve(std::move(on_inbound)); }
  void StopServing() override { port_->StopServing(); }
  void Open(const std::string& peer_id, const std::chrono::milliseconds within, pp::amp::PortHandlers handlers,
            mesh::MeshPortOpenCb done) override {
    port_->Open(peer_id, within, std::move(handlers),
                [runtime = &runtime_, done = std::move(done)](pp::amp::PortOpenRoe opened) {
                  if (!done) {
                    return;
                  }
                  if (!opened) {
                    done(opened.error());
                    return;
                  }
                  const mesh::PeerLinkKind kind = KindOf(*runtime, opened.value().link);
                  done(mesh::MeshPortChannel{.channel = std::move(opened.value()), .kind = kind});
                });
  }
  bool CanReach(const std::string& peer_id) const override {
    const pp::amp::AmpGuest guest = runtime_.Guest();
    return !peer_id.empty() &&
           (guest.IsReachable(peer_id) || guest.IsConnected(peer_id) || guest.GetLinkSnapshot(peer_id).has_endpoint);
  }
  std::optional<pp::amp::AmpGuest> Guest() const override { return runtime_.Guest(); }

private:
  pp::amp::AmpRuntime& runtime_;
  std::shared_ptr<pp::amp::ProtocolPort> port_;
};

} // namespace

std::shared_ptr<BroadcastPort> MeshBroadcastPort(std::shared_ptr<mesh::MeshPort> port) {
  return port ? std::make_shared<MeshPortAdapter>(std::move(port)) : nullptr;
}

std::shared_ptr<BroadcastPort> AmpBroadcastPort(pp::amp::AmpRuntime& runtime, const std::string& protocol_id,
                                                const pp::amp::ChannelPolicy& policy) {
  std::shared_ptr<pp::amp::ProtocolPort> port = runtime.Port(protocol_id, policy);
  return port ? std::make_shared<AmpPortAdapter>(runtime, std::move(port)) : nullptr;
}

void PortRoundTrip(const std::shared_ptr<BroadcastPort>& port, const std::string& peer_id, std::vector<uint8_t> request,
                   const std::chrono::milliseconds timeout, const PortRoundTripErrors& errors,
                   std::function<void(Roe<std::vector<uint8_t>>)> done) {
  auto settled = std::make_shared<std::atomic<bool>>(false);
  auto session_holder = std::make_shared<std::shared_ptr<pp::amp::ChannelSession>>();
  // Once, whichever comes first: the answer, a failure or the deadline. The session's handlers capture this: the
  // holder lets go of the session here, so session → handler → holder → session never outlives the answer.
  auto finish = std::make_shared<std::function<void(Roe<std::vector<uint8_t>>)>>(
      [done = std::move(done), settled, session_holder](Roe<std::vector<uint8_t>> value) {
        if (settled->exchange(true, std::memory_order_acq_rel)) {
          return;
        }
        if (auto session = std::exchange(*session_holder, nullptr)) {
          session->Close();
        }
        if (done) {
          done(std::move(value));
        }
      });
  if (!port || !port->CanReach(peer_id)) {
    (*finish)(errors.not_reachable);
    return;
  }
  const auto deadline = Clock::now() + timeout;
  pp::amp::PortHandlers handlers;
  handlers.on_frame = [finish, no_reply = errors.no_reply](Roe<std::vector<uint8_t>> frame) {
    if (!frame) {
      (*finish)(no_reply);
      return false;
    }
    (*finish)(std::move(frame.value()));
    return false;
  };
  handlers.on_closed = [finish, no_reply = errors.no_reply](const pp::amp::ChannelEnd& end) {
    (*finish)(WithDetail(no_reply, end.text));
  };
  port->Open(peer_id, timeout, std::move(handlers),
             [port, request = std::move(request), finish, settled, session_holder, deadline,
              errors](mesh::MeshPortOpenRoe opened) mutable {
               if (!opened) {
                 (*finish)(WithDetail(errors.open_failed, opened.error().message));
                 return;
               }
               std::shared_ptr<pp::amp::ChannelSession> session = opened.value().channel.session;
               if (settled->load(std::memory_order_acquire)) {
                 if (session) {
                   session->Close();
                 }
                 return;
               }
               *session_holder = session;
               if (!session) {
                 (*finish)(errors.open_failed);
                 return;
               }
               if (auto sent = session->Send(std::move(request)); !sent) {
                 (*finish)(WithDetail(errors.send_failed, sent.error().message));
                 return;
               }
               // The reply's deadline, on Amp's clock (the read timeout is the channel's own backstop).
               const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now());
               std::optional<pp::amp::AmpGuest> guest = port->Guest();
               if (remaining.count() <= 0) {
                 (*finish)(errors.timed_out);
               } else if (guest) {
                 guest->PostAfter(remaining, [finish, timed_out = errors.timed_out]() { (*finish)(timed_out); });
               }
             });
}

struct PortRequestServer::State : std::enable_shared_from_this<State> {
  Answer answer;
  WorkerPost post_worker;
  std::atomic<bool> stopped{true};

  /** A peer's request channel (on the io lane): kept open for the worker's reply (InboundReply.h). */
  void HandleInbound(pp::amp::PortChannel channel, std::function<void(std::function<void()>)> post_io) {
    if (stopped.load(std::memory_order_acquire) || channel.peer_id.empty() || !channel.session) {
      if (channel.session) {
        channel.session->Reset();
      }
      return;
    }
    (void)channel.session->SetPolicy(BroadcastRpcInboundPolicy());
    // The handler holds its session (nothing else does): a closed session drops its handlers, and the session with
    // them.
    std::shared_ptr<pp::amp::ChannelSession> own = channel.session;
    std::weak_ptr<State> weak = weak_from_this();
    channel.session->SetFrameHandler(
        [weak, own, remote_peer_id = channel.peer_id, post_io = std::move(post_io)](Roe<std::vector<uint8_t>> frame) {
          auto self = weak.lock();
          if (!self || !own || !frame || self->stopped.load(std::memory_order_acquire)) {
            return false;
          }
          // `reply` closes the channel once its last owner (the worker's task) lets go.
          auto reply = mesh::MakeInboundReply(own, post_io);
          auto task = [weak, reply, remote_peer_id, body = std::move(frame.value())]() mutable {
            auto state = weak.lock();
            if (!state || state->stopped.load(std::memory_order_acquire) || !state->answer) {
              return;
            }
            if (std::optional<std::vector<uint8_t>> out = state->answer(std::move(body), remote_peer_id)) {
              reply->Send(std::move(*out));
            }
          };
          if (self->post_worker) {
            self->post_worker(std::move(task));
          } else {
            task();
          }
          return true;
        });
  }
};

PortRequestServer::PortRequestServer(Answer answer, WorkerPost post_worker) : state_(std::make_shared<State>()) {
  state_->answer = std::move(answer);
  state_->post_worker = std::move(post_worker);
}

PortRequestServer::~PortRequestServer() {
  Stop();
}

bool PortRequestServer::Attach(std::shared_ptr<BroadcastPort> port) {
  std::shared_ptr<BroadcastPort> old;
  {
    std::lock_guard lock(mu_);
    old = std::exchange(port_, port);
  }
  if (old && old != port) {
    old->StopServing();
  }
  if (!port) {
    state_->stopped.store(true, std::memory_order_release);
    return false;
  }
  state_->stopped.store(false, std::memory_order_release);
  std::weak_ptr<State> weak = state_;
  std::weak_ptr<BroadcastPort> weak_port = port;
  return port->Serve([weak, weak_port](pp::amp::PortChannel channel) {
    auto state = weak.lock();
    auto serving = weak_port.lock();
    if (!state || !serving) {
      if (channel.session) {
        channel.session->Reset();
      }
      return;
    }
    // The reply goes to the lane through the port: nothing once it is detached (the mesh stopping), so a worker's late
    // reply never reaches a runtime that is gone.
    auto post_io = [weak_port](std::function<void()> task) {
      if (auto live = weak_port.lock()) {
        if (std::optional<pp::amp::AmpGuest> guest = live->Guest()) {
          guest->PostToIo(std::move(task));
        }
      }
    };
    state->HandleInbound(std::move(channel), std::move(post_io));
  });
}

void PortRequestServer::Stop() {
  state_->stopped.store(true, std::memory_order_release);
  std::shared_ptr<BroadcastPort> port;
  {
    std::lock_guard lock(mu_);
    port = std::exchange(port_, nullptr);
  }
  if (port) {
    port->StopServing();
  }
}

} // namespace pbr
