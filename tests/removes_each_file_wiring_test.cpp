// The removes that have no harness of their own (they need the whole app, or are one file in its own folder) still go
// through RemoveEachFile: a refused file leaves only itself there too (the helper's own tests show what it does;
// the chat store's removal, which Reset chats calls, is tested in storage). Read from the source, as the app runs them.
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace {

std::string ReadSource(const std::string& relative) {
  std::ifstream in(std::filesystem::path(PP_SOURCE_DIR) / relative);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

std::string FunctionBody(const std::string& source, const std::string& signature) {
  const size_t begin = source.find(signature);
  if (begin == std::string::npos) {
    return {};
  }
  return source.substr(begin, source.find("\n}\n", begin) - begin);
}

void ExpectRemovesEachFile(const std::string& source, const std::string& signature, const std::string& call) {
  const std::string body = FunctionBody(ReadSource(source), signature);
  ASSERT_FALSE(body.empty()) << signature << " is not in " << source;
  EXPECT_NE(body.find(call), std::string::npos) << signature << " removes through " << call;
  EXPECT_EQ(body.find("remove_all("), std::string::npos) << signature << " never stops at the first refusal";
}

TEST(RemovesEachFileWiringTest, TheResetsAndThePickCopyRemoveFileByFile) {
  ExpectRemovesEachFile("src/app/Application.cpp", "Roe<void> Application::ResetChatData() {",
                        "storage::RemoveChatStoreFiles(profile_dir)");
  ExpectRemovesEachFile("src/app/Application.cpp", "Roe<void> Application::ResetActiveProfile() {",
                        "platform::RemoveEachFile(PathFromUtf8(profile_dir))");
  ExpectRemovesEachFile("src/app/Bootstrap.cpp", "Roe<void> RemoveOldFormatProfiles(ProfileRegistry& registry) {",
                        "platform::RemoveEachFile(PathFromUtf8(dir))");
  ExpectRemovesEachFile("src/platform/NativeFileDialog_Default.cpp",
                        "void RemoveImportedPick(const ImportedPick& pick) {", "RemoveEachFileOrLog(");
}

// Reset chats goes on when a file stays: the store opens again and the kept public sessions go back before it says
// files stayed (the storage tests show the same for a profile.db below its floor).
TEST(RemovesEachFileWiringTest, ResetChatsKeepsThePublicSessionsWhenAFileStays) {
  const std::string body =
      FunctionBody(ReadSource("src/app/Application.cpp"), "Roe<void> Application::ResetChatData() {");
  ASSERT_FALSE(body.empty());
  const size_t removed = body.find("storage::RemoveChatStoreFiles(profile_dir)");
  const size_t reopened = body.find("product_->OpenProfile(", removed);
  const size_t saved = body.find("psk->Save(record)", removed);
  const size_t said = body.find("file(s) stayed", removed);
  ASSERT_NE(removed, std::string::npos);
  ASSERT_NE(reopened, std::string::npos);
  ASSERT_NE(saved, std::string::npos);
  ASSERT_NE(said, std::string::npos);
  EXPECT_LT(saved, said) << "the sessions go back before the reset says files stayed";
  const std::string between = body.substr(removed, reopened - removed);
  EXPECT_EQ(between.find("return "), std::string::npos) << "nothing returns between the removal and the reopen";
}

} // namespace
