/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "LineDirectiveEmitter.h"

#include <algorithm>
#include <cassert>

namespace hermes::sh {

void LineDirectiveEmitter::writeAndCount(const char *ptr, size_t size) {
  numNewlines_ += std::count(ptr, ptr + size, '\n');
  os_.write(ptr, size);
}

void LineDirectiveEmitter::write_impl(const char *ptr, size_t size) {
  if (enabled_) {
    // We write the given bytes in newline-delimited chunks, with line
    // directives potentially separating the chunks. This is the beginning of
    // the current chunk we are going to write.
    const char *chunkBegin = ptr;
    bool seenNewline = endedOnNewline_;
    for (const char *cur = ptr, *e = ptr + size; cur < e; ++cur) {
      // If we see a newline, commit the current chunk, including the newline.
      if (*cur == '\n') {
        seenNewline = true;
        writeAndCount(chunkBegin, (cur - chunkBegin) + 1);
        chunkBegin = cur + 1;
      } else if (seenNewline) {
        // This is the first non-newline character after we have seen a
        // newline. Insert the line directive.
        writeLineDirective(info_);
        seenNewline = false;
      }
    }
    // Write whatever remaining characters there are.
    writeAndCount(chunkBegin, (ptr + size) - chunkBegin);
  } else {
    writeAndCount(ptr, size);
  }
  endedOnNewline_ = size && ptr[size - 1] == '\n';
}

void LineDirectiveEmitter::writeLineDirective(const LineDirectiveInfo &info) {
  os_ << "#line " << info.first << " \"";
  os_.write_escaped(info.second) << "\"\n";
  ++numNewlines_;
}

void LineDirectiveEmitter::setDirectiveInfo(
    SMLoc loc,
    SourceErrorManager &srcMgr) {
  if (loc.isValid()) {
    hermes::SourceErrorManager::SourceCoords coords;
    if (srcMgr.findBufferLineAndLoc(loc, coords)) {
      llvh::StringRef filename = srcMgr.getSourceUrl(coords.bufId);
      LineDirectiveInfo newInfo = {coords.line, filename};
      if (newInfo != info_) {
        flush();
        info_ = newInfo;
      }
    }
  }
}

void LineDirectiveEmitter::enableLineDirectives() {
  flush();
  enabled_ = true;
}

void LineDirectiveEmitter::disableLineDirectives() {
  flush();
  assert(endedOnNewline_ && "Must be at the start of a line");
  enabled_ = false;
  // The directive names the line after it. Lines start at 1.
  writeLineDirective({numNewlines_ + 2, outputName_});
  // Reset the line directive information when we disable. We shouldn't carry
  // over line info between uses of the emitter.
  info_ = LineDirectiveInfo{};
}

} // namespace hermes::sh
