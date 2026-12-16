#include "platform/IncomingLink.h"

#include "common/runtime/AppRuntime.h"
#include "platform/types/Names.h"

#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <utility>
#include <vector>

#if defined(__ANDROID__)
#include <jni.h>
#endif

namespace pp::dude::platform {

namespace {

std::mutex g_mutex;
std::function<void(std::string)> g_handler;
std::vector<std::string> g_waiting;

void PostToHandler(std::function<void(std::string)> handler, std::string link) {
  AppRuntime::PostUI([handler = std::move(handler), link = std::move(link)]() { handler(link); });
}

} // namespace

bool IncomingLink::LooksLikeLink(const std::string_view text) {
  const size_t colon = text.find(':');
  if (colon == std::string_view::npos || colon < 2) {
    return false;
  }
  if (!std::isalpha(static_cast<unsigned char>(text[0]))) {
    return false;
  }
  for (size_t i = 1; i < colon; ++i) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    if (!std::isalnum(c) && c != '+' && c != '-' && c != '.') {
      return false;
    }
  }
  return true;
}

bool IncomingLink::DeliverIfCardFile(const std::string& path) {
  std::string extension = std::filesystem::path(path).extension().string();
  for (char& c : extension) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  if (extension != ".ppcard") {
    return false;
  }
  constexpr std::uintmax_t kMaxCardFileBytes = 128 * 1024; // pp-specs CARD.md: a card file is at most 128 KiB
  std::error_code size_error;
  const std::uintmax_t size = std::filesystem::file_size(path, size_error);
  if (size_error || size > kMaxCardFileBytes) {
    return false; // too large to be a card: never read whole
  }
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return false;
  }
  std::string text((std::istreambuf_iterator<char>(in)), {});
  if (text.size() > kMaxCardFileBytes) {
    return false; // grew while read
  }
  Deliver(std::move(text));
  return true;
}

void IncomingLink::Deliver(std::string link) {
  std::function<void(std::string)> handler;
  {
    std::lock_guard lock(g_mutex);
    if (!g_handler) {
      g_waiting.push_back(std::move(link));
      return;
    }
    handler = g_handler;
  }
  PostToHandler(std::move(handler), std::move(link));
}

void IncomingLink::SetHandler(std::function<void(std::string link)> handler) {
  std::vector<std::string> waiting;
  {
    std::lock_guard lock(g_mutex);
    g_handler = handler;
    if (handler) {
      waiting.swap(g_waiting);
    }
  }
  for (std::string& link : waiting) {
    PostToHandler(handler, std::move(link));
  }
}

} // namespace pp::dude::platform

#if defined(__ANDROID__)
/** PpLinkBridge.nativeOnOpenLink: the activity's VIEW intent for a scheme the app registered. */
extern "C" JNIEXPORT void JNICALL Java_dev_pp_1browser_app_PpLinkBridge_nativeOnOpenLink(JNIEnv* env, jclass,
                                                                                         jstring link) {
  if (!link) {
    return;
  }
  const char* chars = env->GetStringUTFChars(link, nullptr);
  if (!chars) {
    return;
  }
  std::string value(chars);
  env->ReleaseStringUTFChars(link, chars);
  pp::dude::platform::IncomingLink::Deliver(std::move(value));
}
#endif
