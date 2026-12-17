/**
 * @file tests/unit/test_audio_host_sink.cpp
 * @brief apollo-lts: tests for the choice of the audio device restored after a stream (src/audio_host_sink.*).
 */
#include "../tests_common.h"

#include <src/audio_host_sink.h>

using namespace audio;

namespace {
  const std::string monitor = "{0.0.0.00000000}.{monitor}";
  const std::string headset = "{0.0.0.00000000}.{headset}";
  const std::string steam = "{0.0.0.00000000}.{steam}";

  bool is_steam(const std::string &device) {
    return device == steam;
  }
}  // namespace

TEST(AudioHostSink, UnchangedDefaultIsKept) {
  EXPECT_EQ(choose_host_sink(headset, headset, "", is_steam).sink, headset);
  EXPECT_EQ(choose_host_sink(headset, std::nullopt, "", is_steam).sink, headset);
  EXPECT_EQ(choose_host_sink(headset, std::nullopt, monitor, is_steam).sink, headset);
}

TEST(AudioHostSink, DefaultMovedToVirtualSinkDuringDisplayChange) {
  // Headset off, monitor default, the monitor's audio endpoint drops while the display changes and Windows falls
  // back to Steam Streaming Speakers: restore the monitor, not Steam.
  EXPECT_EQ(choose_host_sink(steam, monitor, monitor, is_steam).sink, monitor);
  EXPECT_EQ(choose_host_sink(steam, monitor, "", is_steam).sink, monitor);
}

TEST(AudioHostSink, DefaultMovedToAnotherRealDeviceDuringDisplayChange) {
  EXPECT_EQ(choose_host_sink(headset, monitor, "", is_steam).sink, monitor);
}

TEST(AudioHostSink, VirtualSinkIsNeverRecordedAsTheUsersDevice) {
  // A snapshot that is the virtual sink is ignored.
  EXPECT_EQ(choose_host_sink(headset, steam, "", is_steam).sink, headset);
  // Steam was already the default (left over): fall back to audio_sink.
  EXPECT_EQ(choose_host_sink(steam, std::nullopt, monitor, is_steam).sink, monitor);
  EXPECT_EQ(choose_host_sink(steam, steam, monitor, is_steam).sink, monitor);
}

TEST(AudioHostSink, NothingBetterKnownKeepsUpstreamBehavior) {
  EXPECT_EQ(choose_host_sink(steam, std::nullopt, "", is_steam).sink, steam);
  EXPECT_EQ(choose_host_sink(steam, std::nullopt, steam, is_steam).sink, steam);
  EXPECT_EQ(choose_host_sink("", std::nullopt, "", is_steam).sink, "");
  EXPECT_EQ(choose_host_sink("", std::nullopt, monitor, is_steam).sink, monitor);
}

TEST(AudioHostSink, EmptySnapshotIsIgnored) {
  EXPECT_EQ(choose_host_sink(headset, std::string {}, "", is_steam).sink, headset);
}

TEST(AudioHostSinkGuard, ReassertsOnlyWhenTheDefaultFellToTheVirtualSink) {
  // Display restored after the stream, monitor endpoint dropped again, Windows picked Steam: put the monitor back.
  EXPECT_TRUE(should_reassert_host_sink(steam, monitor, true, is_steam));
  // The monitor is not back yet: wait.
  EXPECT_FALSE(should_reassert_host_sink(steam, monitor, false, is_steam));
  // Already right.
  EXPECT_FALSE(should_reassert_host_sink(monitor, monitor, true, is_steam));
  // The user (or Windows) picked another real device: never override it.
  EXPECT_FALSE(should_reassert_host_sink(headset, monitor, true, is_steam));
  // Nothing sensible to restore.
  EXPECT_FALSE(should_reassert_host_sink(steam, "", true, is_steam));
  EXPECT_FALSE(should_reassert_host_sink(steam, steam, true, is_steam));
}
