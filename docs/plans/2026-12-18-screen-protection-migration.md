# Screen protection switch migration

## Goal

Add the P012 user switch to the current settings and shell architecture. It controls protection for the PIN gate and Account & security page; the visible recovery phrase stays protected even when the switch is off. Protection defaults on for existing and new profiles. Linux does not show the switch because it has no platform enforcement.

## Steps and acceptance

1. Add the profile preference with a true default and compatible optional JSON read/write; cover default, serialization, and legacy files in config tests.
2. Add a Security section switch with localized platform-accurate help, hide it on Linux, and save only this preference immediately; cover preference projection and scoped save.
3. Add a pure secure-screen policy and update ShellHost to raise protection immediately but lower it only after a secret-free frame is presented in the foreground; cover policy transitions and shell notification path.
4. Update P012 and the architecture/docs index to describe switchable secret-page protection and platform limits. Run formatting and cheap source/doc checks; leave builds and device validation to the integrating agent.

## Dependencies and validation

- Depends on current `SecureScreen` platform adapters and `Application::Run` present points.
- Parent agent owns builds and hardware checks. Required follow-up: focused config, settings, and view tests, then desktop/Android/iOS validation of the actual OS exclusion mechanisms.
- Deliberately omit the old local-only `PP_BROWSER_DEV_SCREEN_PROTECTION_OFF` option; the accepted product default remains on in every build.

## Implemented and verified

Mac Release app build passed. Config JSON30, settings7, pure protection policy6 and rendered settings/security18 tests passed; policy suite repeated50 times. All app lint checks passed. Independent review's failed-swap issue was fixed by returning SDL3 swap success from the backend, passing it through both draw paths, and retaining protection on failure; a regression covers that path. Final review accepted the correction. Platform capture/app-switcher enforcement has not been verified on devices. CI/merge tracked in the integration plan.
