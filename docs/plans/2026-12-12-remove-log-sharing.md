# Remove app log collection and sharing

Scope: delete Collect run logs, Collect crash logs and Send logs from the product, including their implementations and preferences. Keep the developer log and current plus five previous launches. ID, contact-card, copy, sharing and QR behavior stay at main.

1. Remove controls, bindings, archive sending and its one-off recipient picker. Status: implemented; normal New chat and settings tests passed.
2. Remove collection preferences, crash capture/upload startup, and Metrics/Diag file sinks. Add portable developer-history policy. Status: implemented; two filesystem tests passed 50 shuffled repetitions, covering five previous launches and unrelated files.
3. Update stable logging, diagnostics, configuration and data-layout docs. Status: completed. Generic shared-library diagnostics remain available to other consumers; existing old artifacts are untouched.
4. Validate native builds, relevant tests, static checks and independent diff review. Status: Mac/iOS Release builds and signing passed; independent audit found no remaining issues. Local app 17, settings 109, GUI 238 and view 51 cases passed. Data: 99 passed, 1 skip, 2 pre-existing tester/Store fixture mismatches in BackendTableConfigTest; this is not a full-suite pass. Packaged GUI tests use Resources/assets beside their executable in the ignored build tree.
5. Device and release. Status: installed PP DEV (logs-only-1212) on Kenneth's Mac and iPhone 11; user confirmed the logging controls are gone. Corrected the local iOS signing invocation to use assets/branding/app-icon-dev.png; the dev TestFlight workflow already uses this red DEV banner. Commit/CI/release authorized, pending CI and repository review requirements.

Review decision: UpdateCard now uses the active AppPaths data root instead of the removed logging helper's cached default root. A config.data_dir override can show an old dismissed update card again once; no identity or user content moves.

Build baseline: merged main #1011 and official HTTPS fix #1013 (core v6.6.1), followed by documentation-only #1015. No local core override. ID/contact-card experiments were fully reverted and independently checked. App-lab smoke was not run; bootstrap lifecycle, registration, restore and account gates are unchanged. Real device confirmation covers the removed settings controls, not all application features.
