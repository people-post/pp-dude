#include "platform/os/OsBrokenPipe.h"

#include <gtest/gtest.h>

#if !defined(_WIN32)

#include "platform/os/OsProcess.h"

#include <cerrno>
#include <signal.h>
#include <string>
#include <sys/socket.h>
#include <unistd.h>
#include "platform/types/Names.h"

namespace {

/** Puts SIGPIPE back as the test found it. */
class OsBrokenPipeTest : public ::testing::Test {
protected:
  void SetUp() override { ASSERT_EQ(sigaction(SIGPIPE, nullptr, &before_), 0); }
  void TearDown() override { sigaction(SIGPIPE, &before_, nullptr); }

private:
  struct sigaction before_{};
};

} // namespace

// The Mac app ended by itself seconds after a start, with no crash report: a peer had closed first.
TEST_F(OsBrokenPipeTest, AWriteToAClosedEndFailsAndTheProcessGoesOn) {
  signal(SIGPIPE, SIG_DFL);
  pp::dude::platform::os::IgnoreBrokenPipeSignal();

  int ends[2] = {-1, -1};
  ASSERT_EQ(pipe(ends), 0);
  close(ends[0]);
  errno = 0;
  EXPECT_EQ(write(ends[1], "x", 1), -1);
  EXPECT_EQ(errno, EPIPE);
  close(ends[1]);

  ASSERT_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, ends), 0);
  close(ends[0]);
  errno = 0;
  EXPECT_EQ(write(ends[1], "x", 1), -1);
  EXPECT_EQ(errno, EPIPE);
  close(ends[1]);
}

// An ignored signal stays ignored across exec: a child (an MCP server) gets the usual one back.
TEST_F(OsBrokenPipeTest, AChildStillHasTheUsualSignal) {
  pp::dude::platform::os::IgnoreBrokenPipeSignal();
  pp::dude::platform::os::OsProcessPipe process;
  ASSERT_TRUE(process.Start("/bin/sh", {"-c", "echo started; kill -PIPE $$; echo went-on"}));
  std::string out;
  char buffer[256];
  for (int n = process.Read(buffer, sizeof(buffer), 5000); n > 0; n = process.Read(buffer, sizeof(buffer), 5000)) {
    out.append(buffer, static_cast<size_t>(n));
  }
  process.Stop();
  EXPECT_EQ(out, "started\n");
}

#endif
