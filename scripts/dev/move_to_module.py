#!/usr/bin/env python3
"""Moves a capability into modules/<name>/ in namespace pp::<name>, or a part of src/ into src/<name>/ in namespace
pp::dude::<name> (pp-specs cpp-source-layout CS006; docs/architecture/SRC_LAYOUT.md § Moving there). It moved the comms
modules here before they left for pp-cpp-comms (CR030 step 3); now broadcast and social (modules/, which stay separate
until they leave too) and the app's own modules (src/<name>/: APP_MODULES).

What it does, mechanically (no hand edits mixed in; run it again on a branch that touches the module to rebase it):
- `git mv`s the capability's folders to their roles: its common layer to `<name>/types/`, its lib and domain layers
  to `<name>/`, its feature layer to `<name>/hub/` (subfolders as the table below names them), with their tests/ and
  testing/; its CMakeLists.txt, docs/ and text_keys.txt to `modules/<name>/`. The per-layer CMakeLists.txt files go:
  the module's is written by hand in the same commit (merging layers is not mechanical). An app module that is one
  folder keeps its CMakeLists.txt files ("keep_cmake"); the folder that adds it is edited by hand.
- Rewrites every `#include`/`#import` of the old paths in the whole tree.
- In the moved files: `namespace pbr` becomes `pp::<name>`, `pbr::` becomes `pp::<name>::`, and the bridge headers
  (common/PbrCompat.h, common/MeshAlias.h) give way to the module's own `<name>/types/Names.h`, which brings in core's
  names and the modules below it.
- Renames the module's CMake targets everywhere (CS rule 8: a module with its own prefix is its own `<ns>`).

Usage: scripts/dev/move_to_module.py <name>   (from the repo root, on a clean tree)
       scripts/dev/move_to_module.py <name> <old>=<new> ...
The second form moves single files into an app module that exists already (the GUI split, SRC_LAYOUT step 6): <old>
is under src/, <new> under src/<name>/ (`gui/shell/WindowTitle.h=shell/WindowTitle.h`). Their includes, their
`namespace pbr` and the forward declarations follow as above; a file from another app module (`present/…`) takes this
module's namespace and Names.h instead of that one's. The module's tables and targets stay as they are.
"""

from __future__ import annotations

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

# name: (folder moves (old under capabilities/<name>/src → new under modules/<name>), target renames, modules below)
MODULES: dict[str, dict] = {
    "social": {
        "dirs": [("lib/posts", "")],
        "targets": {"pp_lib_posts_testing": "pp_social_testing", "pp_lib_posts": "pp_social"},
        "below": [],
    },
    "broadcast": {
        "dirs": [("lib/broadcast", ""), ("feature/broadcast", "hub")],
        "targets": {"pp_broadcast": "pp_broadcast", "pp_broadcast_hub": "pp_broadcast_hub"},
        "below": ["content", "delivery", "media", "live"],
    },
}

# The app's own modules (src/<name>/, namespace pp::dude::<name>): old folders under src/. "below" names the modules
# whose names this one reads unqualified (their <name>/types/Names.h): app modules (pp::dude::<name>) and
# pp-cpp-comms' or modules/' (pp::<name>).
APP_MODULES: dict[str, dict] = {
    "platform": {
        "dirs": [("foundation/platform", ""), ("foundation/product", "")],
        "targets": {"pp_foundation_platform_core": "pp_dude_platform_core", "pp_foundation_platform": "pp_dude_platform"},
        "below": [],
        "keep_cmake": True,
        # Nested namespaces it shares with pp-cpp-core (pp::core::os): its own hides core's, so both read each other.
        "shared_namespaces": ["os"],
    },
    "config": {
        "dirs": [("foundation/data", "")],
        "targets": {"pp_foundation_data": "pp_dude_config"},
        "below": ["platform"],
        "keep_cmake": True,
    },
    "i18n": {
        "dirs": [("foundation/i18n", "")],
        "targets": {"pp_foundation_i18n": "pp_dude_i18n"},
        "below": ["platform"],
        "keep_cmake": True,
    },
    "storage": {
        "dirs": [("lib/storage", "")],
        "targets": {"pp_lib_storage": "pp_dude_storage"},
        "below": ["content", "delivery", "conversation", "messaging", "calls", "social"],
        "keep_cmake": True,
    },
    "scan": {
        "dirs": [("lib/scan", "")],
        "targets": {"pp_lib_scan": "pp_dude_scan"},
        "below": ["media"],
        "keep_cmake": True,
    },
    "ai": {
        "dirs": [("lib/ai", ""), ("feature/ai", "hub")],
        "targets": {"pp_lib_ai_conversation": "pp_dude_ai_conversation", "pp_lib_ai_tools": "pp_dude_ai_tools",
                    "pp_lib_ai_mcp": "pp_dude_ai_mcp", "pp_lib_ai": "pp_dude_ai", "pp_feature_ai": "pp_dude_ai_hub"},
        "below": ["platform", "i18n", "config", "delivery", "conversation", "messaging"],
        "keep_cmake": True,
        # Reads both pp::core::os and platform's: its own `os` merges them (it declares no names there).
        "reads_shared": ["os"],
    },
    "product": {
        "dirs": [("feature/product", "")],
        "targets": {"pp_feature_product": "pp_dude_product"},
        "below": ["platform", "i18n", "config", "storage", "ai", "content", "delivery", "pricing", "conversation",
                  "account", "messaging", "media", "live", "calls", "broadcast", "social"],
        "keep_cmake": True,
        "reads_shared": ["os"],
    },
    "view": {
        # The pure UI (SRC_LAYOUT "The view library"): lib/ui and common/ui whole, and the pp_gui_view sources and
        # tests with the gui/ headers they include, each under the same path below gui/.
        "dirs": [("lib/ui", ""), ("common/ui", "")],
        "files": [
            ("gui/BadgeAggregator.cpp", "BadgeAggregator.cpp"),
            ("gui/BadgeAggregator.h", "BadgeAggregator.h"),
            ("gui/CallChromeSync.cpp", "CallChromeSync.cpp"),
            ("gui/CallChromeSync.h", "CallChromeSync.h"),
            ("gui/ChatChromeSync.cpp", "ChatChromeSync.cpp"),
            ("gui/ChatChromeSync.h", "ChatChromeSync.h"),
            ("gui/ChatSurfaceSnapshot.h", "ChatSurfaceSnapshot.h"),
            ("gui/FlowCoordinator.cpp", "FlowCoordinator.cpp"),
            ("gui/FlowCoordinator.h", "FlowCoordinator.h"),
            ("gui/FlowCoordinatorPorts.h", "FlowCoordinatorPorts.h"),
            ("gui/QrFullController.cpp", "QrFullController.cpp"),
            ("gui/QrFullController.h", "QrFullController.h"),
            ("gui/avatar/AvatarViewController.cpp", "avatar/AvatarViewController.cpp"),
            ("gui/avatar/AvatarViewController.h", "avatar/AvatarViewController.h"),
            ("gui/chat/ComposerReturnKey.cpp", "chat/ComposerReturnKey.cpp"),
            ("gui/chat/ComposerReturnKey.h", "chat/ComposerReturnKey.h"),
            ("gui/chat/MessageTimeLabel.cpp", "chat/MessageTimeLabel.cpp"),
            ("gui/chat/MessageTimeLabel.h", "chat/MessageTimeLabel.h"),
            ("gui/chat/RegistrationRecovery.cpp", "chat/RegistrationRecovery.cpp"),
            ("gui/chat/RegistrationRecovery.h", "chat/RegistrationRecovery.h"),
            ("gui/chat/SessionCallRows.cpp", "chat/SessionCallRows.cpp"),
            ("gui/chat/SessionCallRows.h", "chat/SessionCallRows.h"),
            ("gui/contacts/ContactsChromeSync.cpp", "contacts/ContactsChromeSync.cpp"),
            ("gui/contacts/ContactsChromeSync.h", "contacts/ContactsChromeSync.h"),
            ("gui/contacts/ContactsSurfaceSnapshot.h", "contacts/ContactsSurfaceSnapshot.h"),
            ("gui/contacts/PeoplePickerChromeSync.cpp", "contacts/PeoplePickerChromeSync.cpp"),
            ("gui/contacts/PeoplePickerChromeSync.h", "contacts/PeoplePickerChromeSync.h"),
            ("gui/contacts/PeoplePickerSurfaceSnapshot.h", "contacts/PeoplePickerSurfaceSnapshot.h"),
            ("gui/scan/ElementScanPreview.cpp", "scan/ElementScanPreview.cpp"),
            ("gui/scan/ElementScanPreview.h", "scan/ElementScanPreview.h"),
            ("gui/shell/AiDotModel.h", "shell/AiDotModel.h"),
            ("gui/shell/CallKeyPress.cpp", "shell/CallKeyPress.cpp"),
            ("gui/shell/CallKeyPress.h", "shell/CallKeyPress.h"),
            ("gui/shell/DataModelHost.cpp", "shell/DataModelHost.cpp"),
            ("gui/shell/DataModelHost.h", "shell/DataModelHost.h"),
            ("gui/shell/FavoritesRowModel.h", "shell/FavoritesRowModel.h"),
            ("gui/shell/HomeMascotModel.h", "shell/HomeMascotModel.h"),
            ("gui/shell/MascotFigure.cpp", "shell/MascotFigure.cpp"),
            ("gui/shell/MascotFigure.h", "shell/MascotFigure.h"),
            ("gui/shell/MascotPack.cpp", "shell/MascotPack.cpp"),
            ("gui/shell/MascotPack.h", "shell/MascotPack.h"),
            ("gui/shell/NavBarCollapseModel.h", "shell/NavBarCollapseModel.h"),
            ("gui/shell/PageSheetModel.h", "shell/PageSheetModel.h"),
            ("gui/shell/SessionSwipeGesture.cpp", "shell/SessionSwipeGesture.cpp"),
            ("gui/shell/SessionSwipeGesture.h", "shell/SessionSwipeGesture.h"),
            ("gui/shell/SessionSwipeModel.h", "shell/SessionSwipeModel.h"),
            ("gui/shell/ShellAiDot.cpp", "shell/ShellAiDot.cpp"),
            ("gui/shell/ShellAiDot.h", "shell/ShellAiDot.h"),
            ("gui/shell/ShellDrawerOpenGesture.cpp", "shell/ShellDrawerOpenGesture.cpp"),
            ("gui/shell/ShellDrawerOpenGesture.h", "shell/ShellDrawerOpenGesture.h"),
            ("gui/shell/ShellFavoritesSnap.cpp", "shell/ShellFavoritesSnap.cpp"),
            ("gui/shell/ShellFavoritesSnap.h", "shell/ShellFavoritesSnap.h"),
            ("gui/shell/ShellFeedback.cpp", "shell/ShellFeedback.cpp"),
            ("gui/shell/ShellFeedback.h", "shell/ShellFeedback.h"),
            ("gui/shell/ShellFeedbackPorts.h", "shell/ShellFeedbackPorts.h"),
            ("gui/shell/ShellHomeMascot.cpp", "shell/ShellHomeMascot.cpp"),
            ("gui/shell/ShellHomeMascot.h", "shell/ShellHomeMascot.h"),
            ("gui/shell/ShellLargeTitleScroll.cpp", "shell/ShellLargeTitleScroll.cpp"),
            ("gui/shell/ShellLargeTitleScroll.h", "shell/ShellLargeTitleScroll.h"),
            ("gui/shell/ShellLayoutRml.cpp", "shell/ShellLayoutRml.cpp"),
            ("gui/shell/ShellLayoutRml.h", "shell/ShellLayoutRml.h"),
            ("gui/shell/ShellNavBarScroll.cpp", "shell/ShellNavBarScroll.cpp"),
            ("gui/shell/ShellNavBarScroll.h", "shell/ShellNavBarScroll.h"),
            ("gui/shell/ShellNavigationPorts.h", "shell/ShellNavigationPorts.h"),
            ("gui/shell/ShellPageSheetGesture.cpp", "shell/ShellPageSheetGesture.cpp"),
            ("gui/shell/ShellPageSheetGesture.h", "shell/ShellPageSheetGesture.h"),
            ("gui/shell/ShellSplitterDrag.cpp", "shell/ShellSplitterDrag.cpp"),
            ("gui/shell/ShellSplitterDrag.h", "shell/ShellSplitterDrag.h"),
            ("gui/shell/ShellSwipeBackGesture.cpp", "shell/ShellSwipeBackGesture.cpp"),
            ("gui/shell/ShellSwipeBackGesture.h", "shell/ShellSwipeBackGesture.h"),
            ("gui/CallActiveSpeaker.h", "CallActiveSpeaker.h"),
            ("gui/CallAudioFaultToastGate.h", "CallAudioFaultToastGate.h"),
            ("gui/CallSpotlight.h", "CallSpotlight.h"),
            ("gui/CallStatusHint.h", "CallStatusHint.h"),
            ("gui/CallVideoFrameWake.h", "CallVideoFrameWake.h"),
            ("gui/ProfileIconSource.h", "ProfileIconSource.h"),
            ("gui/ScreenAwakeSync.h", "ScreenAwakeSync.h"),
            ("gui/UiLatencyProbe.h", "UiLatencyProbe.h"),
            ("gui/chat/AttachMenuRules.h", "chat/AttachMenuRules.h"),
            ("gui/chat/AttachmentBackfillPolicy.h", "chat/AttachmentBackfillPolicy.h"),
            ("gui/chat/AttachmentPreparing.h", "chat/AttachmentPreparing.h"),
            ("gui/chat/BriefFeedIntent.h", "chat/BriefFeedIntent.h"),
            ("gui/chat/EmojiOnlyScale.h", "chat/EmojiOnlyScale.h"),
            ("gui/chat/HeldAgentSend.h", "chat/HeldAgentSend.h"),
            ("gui/chat/NotificationBody.h", "chat/NotificationBody.h"),
            ("gui/chat/SessionListWindow.h", "chat/SessionListWindow.h"),
            ("gui/chat/SuggestionPayload.h", "chat/SuggestionPayload.h"),
            ("gui/contacts/AddFromSearchDecision.h", "contacts/AddFromSearchDecision.h"),
            ("gui/onboarding/OnboardingRules.h", "onboarding/OnboardingRules.h"),
            ("gui/shell/NotificationTapCover.h", "shell/NotificationTapCover.h"),
            ("gui/shell/SafeAreaSettle.h", "shell/SafeAreaSettle.h"),
            ("gui/shell/ShellBaseHide.h", "shell/ShellBaseHide.h"),
            ("gui/shell/ShellCallChromePorts.h", "shell/ShellCallChromePorts.h"),
            ("gui/tests/view/add_from_search_decision_test.cpp", "tests/add_from_search_decision_test.cpp"),
            ("gui/tests/view/ai_composer_send_slot_test.cpp", "tests/ai_composer_send_slot_test.cpp"),
            ("gui/tests/view/ai_dot_model_test.cpp", "tests/ai_dot_model_test.cpp"),
            ("gui/tests/view/attach_menu_rules_test.cpp", "tests/attach_menu_rules_test.cpp"),
            ("gui/tests/view/attachment_backfill_policy_test.cpp", "tests/attachment_backfill_policy_test.cpp"),
            ("gui/tests/view/attachment_preparing_test.cpp", "tests/attachment_preparing_test.cpp"),
            ("gui/tests/view/avatar_view_test.cpp", "tests/avatar_view_test.cpp"),
            ("gui/tests/view/badge_aggregator_test.cpp", "tests/badge_aggregator_test.cpp"),
            ("gui/tests/view/brief_feed_intent_test.cpp", "tests/brief_feed_intent_test.cpp"),
            ("gui/tests/view/call_active_speaker_test.cpp", "tests/call_active_speaker_test.cpp"),
            ("gui/tests/view/call_audio_fault_toast_gate_test.cpp", "tests/call_audio_fault_toast_gate_test.cpp"),
            ("gui/tests/view/call_chip_dock_test.cpp", "tests/call_chip_dock_test.cpp"),
            ("gui/tests/view/call_chrome_sync_test.cpp", "tests/call_chrome_sync_test.cpp"),
            ("gui/tests/view/call_spotlight_test.cpp", "tests/call_spotlight_test.cpp"),
            ("gui/tests/view/call_status_hint_test.cpp", "tests/call_status_hint_test.cpp"),
            ("gui/tests/view/call_video_frame_wake_test.cpp", "tests/call_video_frame_wake_test.cpp"),
            ("gui/tests/view/chat_call_bar_test.cpp", "tests/chat_call_bar_test.cpp"),
            ("gui/tests/view/chat_chrome_sync_test.cpp", "tests/chat_chrome_sync_test.cpp"),
            ("gui/tests/view/chat_empty_card_test.cpp", "tests/chat_empty_card_test.cpp"),
            ("gui/tests/view/chat_link_colour_test.cpp", "tests/chat_link_colour_test.cpp"),
            ("gui/tests/view/composer_return_key_test.cpp", "tests/composer_return_key_test.cpp"),
            ("gui/tests/view/contacts_chrome_sync_test.cpp", "tests/contacts_chrome_sync_test.cpp"),
            ("gui/tests/view/emoji_only_scale_test.cpp", "tests/emoji_only_scale_test.cpp"),
            ("gui/tests/view/favorites_row_model_test.cpp", "tests/favorites_row_model_test.cpp"),
            ("gui/tests/view/flow_coordinator_test.cpp", "tests/flow_coordinator_test.cpp"),
            ("gui/tests/view/held_agent_send_test.cpp", "tests/held_agent_send_test.cpp"),
            ("gui/tests/view/home_minimal_layout_test.cpp", "tests/home_minimal_layout_test.cpp"),
            ("gui/tests/view/linked_devices_wording_test.cpp", "tests/linked_devices_wording_test.cpp"),
            ("gui/tests/view/list_leading_column_test.cpp", "tests/list_leading_column_test.cpp"),
            ("gui/tests/view/nav_bar_collapse_model_test.cpp", "tests/nav_bar_collapse_model_test.cpp"),
            ("gui/tests/view/new_chat_page_test.cpp", "tests/new_chat_page_test.cpp"),
            ("gui/tests/view/notification_body_test.cpp", "tests/notification_body_test.cpp"),
            ("gui/tests/view/notification_tap_cover_test.cpp", "tests/notification_tap_cover_test.cpp"),
            ("gui/tests/view/onboarding_account_layout_test.cpp", "tests/onboarding_account_layout_test.cpp"),
            ("gui/tests/view/onboarding_rules_test.cpp", "tests/onboarding_rules_test.cpp"),
            ("gui/tests/view/page_sheet_model_test.cpp", "tests/page_sheet_model_test.cpp"),
            ("gui/tests/view/people_picker_chrome_sync_test.cpp", "tests/people_picker_chrome_sync_test.cpp"),
            ("gui/tests/view/profile_icon_source_test.cpp", "tests/profile_icon_source_test.cpp"),
            ("gui/tests/view/reactors_sheet_test.cpp", "tests/reactors_sheet_test.cpp"),
            ("gui/tests/view/registration_recovery_test.cpp", "tests/registration_recovery_test.cpp"),
            ("gui/tests/view/safe_area_settle_test.cpp", "tests/safe_area_settle_test.cpp"),
            ("gui/tests/view/screen_awake_sync_test.cpp", "tests/screen_awake_sync_test.cpp"),
            ("gui/tests/view/session_list_window_test.cpp", "tests/session_list_window_test.cpp"),
            ("gui/tests/view/session_swipe_hit_test.cpp", "tests/session_swipe_hit_test.cpp"),
            ("gui/tests/view/session_swipe_model_test.cpp", "tests/session_swipe_model_test.cpp"),
            ("gui/tests/view/settings_devices_transfer_test.cpp", "tests/settings_devices_transfer_test.cpp"),
            ("gui/tests/view/settings_gating_test.cpp", "tests/settings_gating_test.cpp"),
            ("gui/tests/view/settings_swipe_back_test.cpp", "tests/settings_swipe_back_test.cpp"),
            ("gui/tests/view/shell_base_hide_test.cpp", "tests/shell_base_hide_test.cpp"),
            ("gui/tests/view/suggestion_payload_test.cpp", "tests/suggestion_payload_test.cpp"),
            ("gui/tests/view/theme_stylesheet_parse_test.cpp", "tests/theme_stylesheet_parse_test.cpp"),
            ("gui/tests/view/ui_latency_probe_test.cpp", "tests/ui_latency_probe_test.cpp"),
            ("gui/tests/view/wide_stylesheet_test.cpp", "tests/wide_stylesheet_test.cpp"),
        ],
        "targets": {"pp_lib_ui": "pp_dude_view", "pp_gui_view": "pp_dude_view", "pp_common_ui": "pp_dude_view"},
        "below": [],
        # The fence: the view reads pp-cpp-common's names only, never core's.
        "names": "common",
    },
    "present": {
        # Fills the view from the product (SRC_LAYOUT "Names"): the GUI-free presenters, and the settings commands in
        # present/settings/. The view's app adapter (ViewSystemFromApp.cpp) moves with them.
        "dirs": [("feature/presenters", ""), ("feature/settings", "settings")],
        "targets": {"pp_feature_presenters": "pp_dude_present", "pp_feature_settings": "pp_dude_present_settings"},
        "below": ["platform", "i18n", "config", "storage", "scan", "ai", "product", "view", "content", "delivery",
                  "pricing", "conversation", "account", "messaging", "media", "live", "calls", "broadcast", "social"],
        "keep_cmake": True,
        "reads_shared": ["os"],
    },
}


def resolved(name: str) -> dict:
    """The module's spec with where it comes from and goes to, its include prefix, its namespace and its below
    modules as (prefix, namespace)."""
    if name in MODULES:
        spec = dict(MODULES[name])
        spec.update(src=f"capabilities/{name}/src", dest=f"modules/{name}", ns=f"pp::{name}", capability=True,
                    below=[(b, f"pp::{b}") for b in MODULES[name]["below"]])
    else:
        spec = dict(APP_MODULES[name])
        spec.update(src="src", dest=f"src/{name}", ns=f"pp::dude::{name}", capability=False,
                    below=[(b, f"pp::dude::{b}" if b in APP_MODULES else f"pp::{b}")
                           for b in APP_MODULES[name]["below"]])
    return spec


TEXT_SUFFIXES = {".h", ".hpp", ".cpp", ".cc", ".mm", ".m", ".txt", ".cmake", ".py", ".sh", ".yml", ".yaml"}
SKIP_DIRS = {".git", "third_party", "build", "node_modules"}


def git(*args: str) -> str:
    return subprocess.run(["git", *args], cwd=ROOT, check=True, capture_output=True, text=True).stdout


def tracked_files() -> list[Path]:
    return [ROOT / p for p in git("ls-files").splitlines() if not set(Path(p).parts) & SKIP_DIRS]


def move(name: str, spec: dict) -> list[Path]:
    dest = ROOT / spec["dest"]
    moved: list[Path] = []
    if spec["capability"]:
        top = ROOT / "capabilities" / name
        for item in ("CMakeLists.txt", "docs", "text_keys.txt"):
            if (top / item).exists():
                dest.mkdir(parents=True, exist_ok=True)
                git("mv", str(top / item), str(dest / item))
    for old, new in spec["dirs"]:
        old_dir = ROOT / spec["src"] / old
        new_dir = dest / new if new else dest
        for path in sorted(p for p in old_dir.rglob("*") if p.is_file()):
            rel = path.relative_to(old_dir)
            if rel.name == "CMakeLists.txt" and len(rel.parts) == 1 and not spec.get("keep_cmake"):
                git("rm", "-q", str(path))  # the layer's build: the module's is written by hand
                continue
            if rel.name == "CMakeLists.txt" and rel.parts[0] == "tests" and len(rel.parts) == 2 \
                    and not spec.get("keep_cmake"):
                git("rm", "-q", str(path))  # one tests/CMakeLists.txt per folder, written by hand
                continue
            target = new_dir / rel
            if target.exists():
                raise SystemExit(f"{target.relative_to(ROOT)}: already there (two layers have a file of this name)")
            target.parent.mkdir(parents=True, exist_ok=True)
            git("mv", str(path), str(target))
            moved.append(target)
    for old, new in spec.get("files", []):
        path, target = ROOT / spec["src"] / old, dest / new
        if target.exists():
            raise SystemExit(f"{target.relative_to(ROOT)}: already there")
        target.parent.mkdir(parents=True, exist_ok=True)
        git("mv", str(path), str(target))
        moved.append(target)
    return moved


def include_map(name: str, spec: dict) -> list[tuple[str, str]]:
    pairs = []  # the module's include prefix is its name (modules/ and src/ are include roots)
    for old, new in spec["dirs"]:
        pairs.append((f"{old}/", f"{name}/{new}/" if new else f"{name}/"))
    pairs += [(old, f"{name}/{new}") for old, new in spec.get("files", [])]
    return pairs


def rewrite_includes(files: list[Path], pairs: list[tuple[str, str]]) -> None:
    pattern = re.compile(r'^(\s*#\s*(?:include|import)\s+")(' + "|".join(re.escape(o) for o, _ in pairs) + r')', re.M)
    mapping = dict(pairs)
    for path in files:
        if path.suffix not in {".h", ".hpp", ".cpp", ".cc", ".mm", ".m"} or not path.exists():
            continue
        text = path.read_text(encoding="utf-8", errors="surrogateescape")
        new = pattern.sub(lambda m: m.group(1) + mapping[m.group(2)], text)
        if new != text:
            path.write_text(new, encoding="utf-8", errors="surrogateescape")


def rewrite_namespace(moved: list[Path], name: str, ns: str) -> None:
    names_header = f'#include "{name}/types/Names.h"'
    for path in moved:
        if path.suffix not in {".h", ".hpp", ".cpp", ".cc", ".mm"}:
            continue
        text = path.read_text(encoding="utf-8", errors="surrogateescape")
        new = re.sub(r"\bnamespace pbr(::|\s*\{)", lambda m: f"namespace {ns}" + m.group(1), text)
        new = re.sub(r"\}\s*//\s*namespace pbr\b", f"}} // namespace {ns}", new)
        new = re.sub(r"\busing namespace (::)?pbr\b", lambda m: f"using namespace {m.group(1) or ''}{ns}", new)
        new = re.sub(r"(?<![\w:])(::)?pbr::", lambda m: f"{m.group(1) or ''}{ns}::", new)
        new = re.sub(r'^\s*#include "common/MeshAlias\.h"\n', "", new, flags=re.M)
        if re.search(r'^\s*#include "common/PbrCompat\.h"', new, re.M):
            new = re.sub(r'^(\s*)#include "common/PbrCompat\.h"', r"\1" + names_header, new, count=1, flags=re.M)
        elif ns in new and names_header not in new and not path.name == "Names.h":
            includes = list(re.finditer(r'^\s*#\s*(include|import)\s+[<"].*$', new, re.M))
            if includes:
                at = includes[-1].end()
                new = new[:at] + "\n" + names_header + new[at:]
            else:
                pragma = re.search(r"^#pragma once\s*$", new, re.M)
                at = pragma.end() if pragma else 0
                new = new[:at] + "\n" + names_header + "\n" + new[at:]
        if new != text:
            path.write_text(new, encoding="utf-8", errors="surrogateescape")


def rewrite_from_module(name: str, spec: dict) -> None:
    """Single files leaving another app module (present → view): its namespace and its Names.h become this one's."""
    for old, new in spec.get("files", []):
        source = old.split("/", 1)[0]
        if source == name or source not in APP_MODULES:
            continue
        path = ROOT / spec["dest"] / new
        if path.suffix not in {".h", ".hpp", ".cpp", ".cc", ".mm"}:
            continue
        text = path.read_text(encoding="utf-8", errors="surrogateescape")
        other = resolved(source)["ns"]
        updated = re.sub(rf"(?<![\w:]){re.escape(other)}\b", spec["ns"], text)
        updated = updated.replace(f'#include "{source}/types/Names.h"', f'#include "{name}/types/Names.h"')
        if updated != text:
            path.write_text(updated, encoding="utf-8", errors="surrogateescape")


def write_names_header(name: str, spec: dict) -> Path:
    path = ROOT / spec["dest"] / "types" / "Names.h"
    path.parent.mkdir(parents=True, exist_ok=True)
    ns = spec["ns"]
    if spec.get("names") == "common":
        path.write_text(
            "#pragma once\n"
            f"// The names `{ns}` code reads unqualified (transitional): pp-cpp-common's, and no one else's (the\n"
            "// view's fence, scripts/check/check_view_includes.py). Qualifying them (`common::Value`) can replace this.\n"
            "namespace pp::common {}\n\n"
            f"namespace {ns} {{\n"
            "using namespace ::pp::common;\n"
            f"}} // namespace {ns}\n",
            encoding="utf-8",
        )
        git("add", str(path))
        return path
    below = "".join(f'#include "{b}/types/Names.h"\n' for b, _ in spec["below"])
    uses = "".join(f"using namespace ::{b_ns};\n" for _, b_ns in spec["below"])
    path.write_text(
        "#pragma once\n"
        f"// The names `{ns}` code reads unqualified (transitional): pp-cpp-common's and pp-cpp-core's\n"
        "// (core/types/CommonNames.h), and the modules below it. The module carries its own, so it does\n"
        "// not depend on the app's bridge (compat/common/PbrCompat.h); qualifying the names (`delivery::Foo`, CS002)\n"
        "// can replace these directives later.\n"
        '#include "core/types/CommonNames.h"\n'
        f"{below}\n"
        f"namespace {ns} {{\n"
        "using namespace ::pp::core;\n"
        f"{uses}"
        + "".join(f"namespace {n} {{\nusing namespace ::pp::core::{n};\n"
                  + "".join(f"using namespace ::{b_ns}::{n};\n" for b, b_ns in spec["below"]
                            if n in APP_MODULES.get(b, {}).get("shared_namespaces", []))
                  + f"}} // namespace {n}\n"
                  for n in spec.get("shared_namespaces", []) + spec.get("reads_shared", []))
        + f"}} // namespace {ns}\n",
        encoding="utf-8",
    )
    git("add", str(path))
    return path


def rename_targets(files: list[Path], targets: dict[str, str]) -> None:
    if not targets:
        return
    pattern = re.compile(r"\b(" + "|".join(re.escape(t) for t in sorted(targets, key=len, reverse=True)) + r")\b")
    for path in files:
        if not path.exists() or not (path.name == "CMakeLists.txt" or path.suffix in {".cmake", ".py", ".sh", ".yml"}):
            continue
        if path.name == "move_to_module.py":
            continue  # its own tables name the old targets
        text = path.read_text(encoding="utf-8", errors="surrogateescape")
        new = pattern.sub(lambda m: targets[m.group(1)], text)
        if new != text:
            path.write_text(new, encoding="utf-8", errors="surrogateescape")


def rewrite_paths(files: list[Path], name: str) -> None:
    """Build, check and CI files name the module's folder (`capabilities/<name>` → `modules/<name>`)."""
    pattern = re.compile(r"\bcapabilities/" + re.escape(name) + r"\b")
    for path in files:
        if not path.exists() or not (
            path.name in {"CMakeLists.txt", "CODEOWNERS"} or path.suffix in {".cmake", ".py", ".sh", ".yml"}
        ):
            continue
        text = path.read_text(encoding="utf-8", errors="surrogateescape")
        new = pattern.sub(f"modules/{name}", text)
        if new != text:
            path.write_text(new, encoding="utf-8", errors="surrogateescape")


DEFINITION = re.compile(r"^(class|struct)\s+(?:\[\[[^\]]*\]\]\s*)?(\w+)\b(?:\s+final)?\s*(?::[^;{]*)?\{", re.M)
# Namespace scope only: this tree does not indent inside a namespace, so an indented one is a class member.
FORWARD = re.compile(r"^()(class|struct)\s+(\w+)\s*;[ \t]*(?://.*)?\n", re.M)


def module_types(dest: str) -> dict[str, str]:
    """The classes and structs the module defines at namespace scope (column 0) in its headers: name → keyword."""
    kinds: dict[str, str] = {}
    for path in (ROOT / dest).rglob("*.h"):
        for kind, type_name in DEFINITION.findall(path.read_text(encoding="utf-8", errors="surrogateescape")):
            kinds.setdefault(type_name, kind)
    return kinds


def enclosing(text: str, at: int) -> str | None:
    """The namespace open at `at` (this tree writes `namespace a::b {` and closes with `} // namespace a::b`)."""
    open_ns: list[str] = []
    for m in re.finditer(r"^namespace ([\w:]+) \{(.*\}\s*// namespace [\w:]+)?$|^\} // namespace ([\w:]+)$",
                         text[:at], re.M):
        if m.group(1) and not m.group(2):
            open_ns.append(m.group(1))
        elif m.group(3) and open_ns:
            open_ns.pop()
    return open_ns[-1] if open_ns else None


def fix_forward_declarations(files: list[Path], name: str, spec: dict) -> None:
    """A forward declaration of a moved type in another namespace (`struct ThreadMessage;` in pbr) would declare a
    second type: it becomes one in the module's namespace, before the file's first namespace."""
    kinds = module_types(spec["dest"])
    ns = spec["ns"]
    own = str(ROOT / spec["dest"]) + "/"
    for path in files:
        if path.suffix not in {".h", ".hpp", ".cpp", ".cc", ".mm"} or not path.exists() or str(path).startswith(own):
            continue
        text = path.read_text(encoding="utf-8", errors="surrogateescape")
        found = [m for m in FORWARD.finditer(text) if m.group(3) in kinds and enclosing(text, m.start()) != ns]
        if not found:
            continue
        names = sorted({m.group(3) for m in found})
        for m in reversed(found):
            text = text[: m.start()] + text[m.end() :]
        block = f"namespace {ns} {{\n" + "".join(f"{kinds[n]} {n};\n" for n in names) + f"}} // namespace {ns}\n\n"
        first = re.search(r"^namespace\s", text, re.M)
        at = first.start() if first else len(text)
        text = text[:at] + block + text[at:]
        path.write_text(text, encoding="utf-8", errors="surrogateescape")


def rewrite_source_paths(files: list[Path], name: str, spec: dict) -> None:
    """Paths to the moved folders in tests that read sources, scripts and docs (`capabilities/<name>/src/lib/<name>/`
    → `modules/<name>/`)."""
    pairs = []
    for old, new in spec["dirs"]:
        pairs.append((f"{spec['src']}/{old}", f"{spec['dest']}/{new}".rstrip("/")))
    pairs += [(f"{spec['src']}/{old}", f"{spec['dest']}/{new}") for old, new in spec.get("files", [])]
    if spec["capability"]:
        pairs.append((f"capabilities/{name}/src", f"modules/{name}"))
    for path in files:
        if not path.exists():
            continue
        if path.suffix not in {".h", ".hpp", ".cpp", ".cc", ".mm", ".py", ".sh", ".md", ".yml", ".cmake", ".json",
                               ".txt", ".swift"} and path.name not in {"CODEOWNERS"}:
            continue
        if path.name == "move_to_module.py" or path.as_posix().endswith("docs/architecture/SRC_LAYOUT.md"):
            continue  # the layout page names the old paths in its steps
        text = path.read_text(encoding="utf-8", errors="surrogateescape")
        new = text
        for old, replacement in pairs:
            new = new.replace(old, replacement)
        if new != text:
            path.write_text(new, encoding="utf-8", errors="surrogateescape")


def bridge_for_app(name: str, spec: dict) -> None:
    """pbr code (the app, the capabilities not moved yet) reads the module's names as before."""
    path = ROOT / "compat" / "common" / "PbrCompat.h"
    text = path.read_text(encoding="utf-8")
    ns = spec["ns"]
    line = f"using namespace ::{ns}; // {spec['dest']}\n"
    if re.search(r"^using namespace ::" + re.escape(ns) + r";\s*//", text, re.M):
        return  # bridged already (clang-format may have aligned its comment)
    anchor = "namespace pbr {\nusing namespace ::pp::core;\n"
    if anchor not in text:
        raise SystemExit("compat/common/PbrCompat.h: its `namespace pbr { using namespace ::pp::core;` is not found")
    text = text.replace(anchor, f"namespace {ns} {{}}\n" + anchor + line, 1)
    for n in spec.get("shared_namespaces", []):
        # pbr's own `namespace os { using namespace ::pp::core::os; }` reads the module's too.
        inner = f"namespace {n} {{\nusing namespace ::pp::core::{n};\n"
        if inner not in text:
            raise SystemExit(f"compat/common/PbrCompat.h: no `namespace {n}` bridge for pp::core::{n}")
        text = text.replace(f"namespace {ns} {{}}\n", f"namespace {ns}::{n} {{}}\n", 1)
        text = text.replace(inner, inner + f"using namespace ::{ns}::{n}; // {spec['dest']}\n", 1)
    path.write_text(text, encoding="utf-8")


def main(argv: list[str]) -> int:
    if len(argv) < 2 or (argv[1] not in MODULES and argv[1] not in APP_MODULES) or \
            (len(argv) > 2 and (argv[1] not in APP_MODULES or not all("=" in a for a in argv[2:]))):
        print(__doc__)
        return 2
    name = argv[1]
    spec = resolved(name)
    if len(argv) > 2:
        spec.update(dirs=[], files=[tuple(a.split("=", 1)) for a in argv[2:]], targets={})
    if git("status", "--porcelain", "--untracked-files=no").strip():
        raise SystemExit("the tree has changes: commit or set them aside first")
    moved = move(name, spec)
    files = tracked_files()
    rewrite_includes(files + moved, include_map(name, spec))
    rewrite_namespace(moved, name, spec["ns"])
    rewrite_from_module(name, spec)
    write_names_header(name, spec)
    rename_targets(files, spec["targets"])
    # Full source paths before the folder, or `capabilities/<name>/src/…` would become `modules/<name>/src/…`.
    # third_party/UPSTREAM.json names the vendored files' paths (check_third_party_notices.py).
    rewrite_source_paths(tracked_files() + [ROOT / "third_party" / "UPSTREAM.json"], name, spec)
    if spec["capability"]:
        rewrite_paths([p for p in files if "scripts/dev/move_to_module.py" not in str(p)], name)
    fix_forward_declarations(tracked_files(), name, spec)
    bridge_for_app(name, spec)
    git("add", "-A")
    if spec.get("keep_cmake"):
        print(f"{spec['dest']}: {len(moved)} files moved; add it from its parent's CMakeLists.txt by hand")
    else:
        print(f"{spec['dest']}: {len(moved)} files moved; write {spec['dest']}/CMakeLists.txt and its tests/ by hand")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
