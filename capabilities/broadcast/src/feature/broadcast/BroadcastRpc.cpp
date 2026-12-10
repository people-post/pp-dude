#include "feature/broadcast/BroadcastRpc.h"

#include "mesh/l4/shared/InboundReply.h"

#include "amp/L3/ChannelSession.h"
#include "amp/link/AmpGuest.h"

#include <atomic>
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

bool PortCanReach(const std::shared_ptr<pp::delivery::PeerPort>& port, const std::string& peer_id) {
  // Linked, or an address to dial: the PeerId comms' targets pick for a key that is itself, reached fully.
  return port && !peer_id.empty() && !pp::delivery::PeerTargets{}.Pick(port->Guest(), peer_id).empty();
}

void PortRoundTrip(const std::shared_ptr<pp::delivery::PeerPort>& port, const std::string& peer_id,
                   std::vector<uint8_t> request, const std::chrono::milliseconds timeout,
                   const PortRoundTripErrors& errors, std::function<void(Roe<std::vector<uint8_t>>)> done) {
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
  if (!PortCanReach(port, peer_id)) {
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
  port->Open(peer_id, pp::delivery::PeerReach::Full, timeout, std::move(handlers),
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

bool PortRequestServer::Attach(std::shared_ptr<pp::delivery::PeerPort> port) {
  std::shared_ptr<pp::delivery::PeerPort> old;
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
  std::weak_ptr<pp::delivery::PeerPort> weak_port = port;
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
  std::shared_ptr<pp::delivery::PeerPort> port;
  {
    std::lock_guard lock(mu_);
    port = std::exchange(port_, nullptr);
  }
  if (port) {
    port->StopServing();
  }
}

} // namespace pbr
