/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/Support/SourceErrorManager.h"

#include "gtest/gtest.h"

using namespace hermes;

namespace {

TEST(SourceErrorManagerTest, testFindSMLocFromCoords) {
  SourceErrorManager mgr{};
  auto buf =
      llvh::MemoryBuffer::getMemBuffer("01\n34567\n\n\n\n", "TEST", false);
  auto *start = buf->getBufferStart();
  auto *end = buf->getBufferEnd();

  mgr.addNewSourceBuffer(std::move(buf));

  // Test just a normal position first.
  SourceErrorManager::SourceCoords coords;
  auto loc1 = SMLoc::getFromPointer(start + 5);
  mgr.findBufferLineAndLoc(loc1, coords);
  ASSERT_TRUE(coords.isValid());
  ASSERT_EQ(2, coords.line);
  ASSERT_EQ(3, coords.col);

  auto loc2 = mgr.findSMLocFromCoords(coords);
  ASSERT_EQ(loc1, loc2);

  // Test column 1 in an empty line.
  loc1 = SMLoc::getFromPointer(start + 10);
  mgr.findBufferLineAndLoc(loc1, coords);
  ASSERT_TRUE(coords.isValid());
  ASSERT_EQ(4, coords.line);
  ASSERT_EQ(1, coords.col);

  loc2 = mgr.findSMLocFromCoords(coords);
  ASSERT_EQ(loc1, loc2);

  // Make it the last line.
  loc1 = SMLoc::getFromPointer(start + 11);
  mgr.findBufferLineAndLoc(loc1, coords);
  ASSERT_TRUE(coords.isValid());
  ASSERT_EQ(5, coords.line);
  ASSERT_EQ(1, coords.col);

  loc2 = mgr.findSMLocFromCoords(coords);
  ASSERT_EQ(loc1, loc2);

  // Some errors show unexpected EOF at one past the last character.
  loc1 = SMLoc::getFromPointer(end);
  mgr.findBufferLineAndLoc(loc1, coords);
  ASSERT_TRUE(coords.isValid());
  ASSERT_EQ(6, coords.line);
  ASSERT_EQ(1, coords.col);

  loc2 = mgr.findSMLocFromCoords(coords);
  ASSERT_EQ(loc1, loc2);
}

TEST(SourceErrorManagerTest, CollectMessagesRAIINesting) {
  SourceErrorManager mgr{};
  std::vector<std::string> seen;
  mgr.setDiagHandler(
      [](const llvh::SMDiagnostic &diag, void *ctx) {
        static_cast<std::vector<std::string> *>(ctx)->push_back(
            diag.getMessage().str());
      },
      &seen);
  auto buf = llvh::MemoryBuffer::getMemBuffer("abcde\n", "TEST", false);
  auto *start = buf->getBufferStart();
  mgr.addNewSourceBuffer(std::move(buf));

  // Inner keeps, outer discards => nothing emitted or counted.
  {
    CollectMessagesRAII outer{&mgr, true};
    {
      CollectMessagesRAII inner{&mgr, false};
      mgr.error(SMLoc::getFromPointer(start), "inner-dropped");
    }
  }
  EXPECT_EQ(mgr.getErrorCount(), 0u);
  EXPECT_TRUE(seen.empty());

  // Inner keeps, outer keeps => both emitted in source order.
  {
    CollectMessagesRAII outer{&mgr, false};
    mgr.error(SMLoc::getFromPointer(start + 2), "outer-kept");
    {
      CollectMessagesRAII inner{&mgr, false};
      mgr.error(SMLoc::getFromPointer(start + 1), "inner-kept");
    }
    {
      CollectMessagesRAII discarded{&mgr, true};
      mgr.error(SMLoc::getFromPointer(start), "inner-discarded");
    }
  }
  EXPECT_EQ(mgr.getErrorCount(), 2u);
  ASSERT_EQ(seen.size(), 2u);
  EXPECT_EQ(seen[0], "inner-kept");
  EXPECT_EQ(seen[1], "outer-kept");

  // takeMessages + replayMessages forwards to an active outer collector.
  seen.clear();
  {
    CollectMessagesRAII outer{&mgr, true};
    CollectMessagesRAII::CollectedMessages saved;
    {
      CollectMessagesRAII inner{&mgr, true};
      mgr.error(SMLoc::getFromPointer(start), "replayed-then-dropped");
      EXPECT_TRUE(inner.hasErrors());
      saved = inner.takeMessages();
    }
    CollectMessagesRAII::replayMessages(mgr, std::move(saved));
  }
  EXPECT_EQ(mgr.getErrorCount(), 2u);
  EXPECT_TRUE(seen.empty());
}

TEST(SourceErrorManagerTest, CollectMessagesRAIIErrorLimitAndNoteSuppression) {
  // 1. Replaying collected messages honors errorLimit_ and stops trailing
  // notes after the limiting error.
  {
    SourceErrorManager mgr{};
    mgr.setErrorLimit(1);
    std::vector<std::string> seen;
    mgr.setDiagHandler(
        [](const llvh::SMDiagnostic &diag, void *ctx) {
          static_cast<std::vector<std::string> *>(ctx)->push_back(
              diag.getMessage().str());
        },
        &seen);
    auto buf = llvh::MemoryBuffer::getMemBuffer("abcde\n", "TEST", false);
    auto *start = buf->getBufferStart();
    mgr.addNewSourceBuffer(std::move(buf));

    {
      CollectMessagesRAII outer{&mgr, false};
      mgr.error(SMLoc::getFromPointer(start), "err1");
      mgr.note(SMLoc::getFromPointer(start), "note1");
      mgr.error(SMLoc::getFromPointer(start + 1), "err2");
    }
    EXPECT_EQ(mgr.getErrorCount(), 1u);
    ASSERT_EQ(seen.size(), 2u);
    EXPECT_EQ(seen[0], "err1");
    EXPECT_EQ(seen[1], "too many errors emitted");
  }

  // 2. Partial budget before replay and limit=2 across nested collectors.
  {
    SourceErrorManager mgr{};
    mgr.setErrorLimit(2);
    std::vector<std::string> seen;
    mgr.setDiagHandler(
        [](const llvh::SMDiagnostic &diag, void *ctx) {
          static_cast<std::vector<std::string> *>(ctx)->push_back(
              diag.getMessage().str());
        },
        &seen);
    auto buf = llvh::MemoryBuffer::getMemBuffer("abcde\n", "TEST", false);
    auto *start = buf->getBufferStart();
    mgr.addNewSourceBuffer(std::move(buf));

    mgr.error(SMLoc::getFromPointer(start), "pre");
    {
      CollectMessagesRAII outer{&mgr, false};
      {
        CollectMessagesRAII inner{&mgr, false};
        mgr.error(SMLoc::getFromPointer(start + 1), "inner1");
        mgr.error(SMLoc::getFromPointer(start + 2), "inner2");
      }
    }
    EXPECT_EQ(mgr.getErrorCount(), 2u);
    ASSERT_EQ(seen.size(), 3u);
    EXPECT_EQ(seen[0], "pre");
    EXPECT_EQ(seen[1], "inner1");
    EXPECT_EQ(seen[2], "too many errors emitted");
  }

  // 3. Discarded collector restores lastMessageSuppressed_ in both directions.
  {
    SourceErrorManager mgr{};
    mgr.setWarningStatus(Warning::Misc, false);
    std::vector<std::string> seen;
    mgr.setDiagHandler(
        [](const llvh::SMDiagnostic &diag, void *ctx) {
          static_cast<std::vector<std::string> *>(ctx)->push_back(
              diag.getMessage().str());
        },
        &seen);
    auto buf = llvh::MemoryBuffer::getMemBuffer("abcde\n", "TEST", false);
    auto *start = buf->getBufferStart();
    mgr.addNewSourceBuffer(std::move(buf));

    // A suppressed warning inside a discarded collector must not suppress a
    // note belonging to a prior retained error.
    mgr.error(SMLoc::getFromPointer(start), "primary");
    {
      CollectMessagesRAII discarded{&mgr, true};
      mgr.warning(SMLoc::getFromPointer(start), "suppressed-warn");
    }
    mgr.note(SMLoc::getFromPointer(start), "primary-note");
    ASSERT_EQ(seen.size(), 2u);
    EXPECT_EQ(seen[0], "primary");
    EXPECT_EQ(seen[1], "primary-note");

    // Conversely, an error inside a discarded collector must not un-suppress
    // a note belonging to an earlier suppressed warning.
    seen.clear();
    mgr.warning(SMLoc::getFromPointer(start), "suppressed-warn-2");
    {
      CollectMessagesRAII discarded{&mgr, true};
      mgr.error(SMLoc::getFromPointer(start), "discarded-err");
    }
    mgr.note(SMLoc::getFromPointer(start), "should-stay-suppressed");
    EXPECT_TRUE(seen.empty());

    // Detached replay after a prior suppressed warning restores the
    // unsuppressed state so a subsequent note associated with the replayed
    // error is emitted.
    seen.clear();
    mgr.warning(SMLoc::getFromPointer(start), "suppressed-warn-3");
    CollectMessagesRAII::CollectedMessages detached;
    {
      CollectMessagesRAII inner{&mgr, true};
      mgr.error(SMLoc::getFromPointer(start), "replayed-err");
      detached = inner.takeMessages();
    }
    CollectMessagesRAII::replayMessages(mgr, std::move(detached));
    mgr.note(SMLoc::getFromPointer(start), "replayed-note");
    ASSERT_EQ(seen.size(), 2u);
    EXPECT_EQ(seen[0], "replayed-err");
    EXPECT_EQ(seen[1], "replayed-note");
  }
}

} // end anonymous namespace
