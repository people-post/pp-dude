# Coded failures in the app

**Tier:** architecture

How a layer's errors escalate (`CodedFailure<Err>` / `CodedRoe<T, Err>`: each parent owns its codes, adapter or
owner, the message chain) is pp-cpp-common's
[CODED_FAILURE.md](https://github.com/people-post/pp-cpp-common/blob/main/docs/CODED_FAILURE.md). This page lists
where the app reads codes. The mesh's and Amp's codes are documented in their repositories; the link code table is
[AMP-LINK-ERRORS.md](../contracts/AMP-LINK-ERRORS.md).

## Where codes are used

| Layer | Module | `Err` |
|-------|--------|-------|
| Call media | `LiveLinkCoordinator`, `ILiveTransport::on_failed`, `LivePairPath` (`WrapReachFailure`, `LiveTransportRoe`) | `LiveTransportErr` (`StaleLink`, `StreamClosed`, …) |
| Chat send | `IDirectMessageClient` (`AmpDirectChatTransport::WrapLinkFailure`), `HttpRelayClient::Send` | `DirectSendErr`; relay `AppError` codes → `lib/delivery/DeliveryNotice` (`SendFailureFromDirect` / `SendFailureFromRelay`) |

A feature transport opens through a mesh port and wraps the port's `PortOpenErr`.

**Decisions read codes, never message text:** retry / backoff, "dial a fresh link next time"
(`LiveTransportErr::StaleLink`), a clean stream close (`LiveTransportErr::StreamClosed`), a connected call that
dropped (`LiveTransportErr::Dropped`: never a connect failure), chat send notices.
Past the transport the code becomes what the call screen tells: `CallDirectPath::OnBundleFailed` sends a
`Dropped` to the dropped-call path (`SurfaceDropped`: `direct_report::Dropped`, no connect-failed
bookkeeping), and the media error it reports carries a `CallMediaErrorKind` (`lib/calls/CallMediaError.h`, calls'
since live-sessions S5: `Dropped`, `ConnectTimeout`, `Other`). Live's own give-ups are codes too (`LiveErrorCode` in
`live_event::GaveUp`: `AwayTooLong`, `ShutOut`), which calls words. The notice layer reads the kind (`CallMediaErrorShownOnCallScreen`);
only an `Other`'s words — the hop path's and the 1:1 connect sequence's, which carry no kind — are mapped to
copy by text (`CallMediaErrorUserKey`).
Group-membership controls dispatch on their control type (`InboundMembership`, the receive pipeline's membership step), not text.

**Not coded:** codecs, SQLite, HTTP clients beyond the relay send, and peer transports whose callers
treat every failure the same (`AmpChatHistoryTransport`, `AmpChatBlobTransport`: their callers fall
back to the relay / CDN). Code one when a caller or the UI needs to tell its failures apart.

User-facing copy for terminal failures comes from `AppError` (pp-cpp-core's
[`core/error/AppError.h`](https://github.com/people-post/pp-cpp-core/blob/main/src/core/error/AppError.h)): codes
drive logic, the catalog drives copy.
