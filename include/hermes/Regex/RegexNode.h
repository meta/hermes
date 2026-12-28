/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// -*- C++ -*-
//===--------------------------- regex ------------------------------------===//
//
//                     The LLVM Compiler Infrastructure
//
// This file is dual licensed under the MIT and the University of Illinois Open
// Source Licenses. See LICENSE.TXT for details.
//
//===----------------------------------------------------------------------===//

#ifndef HERMES_REGEX_NODE_H
#define HERMES_REGEX_NODE_H

#include "hermes/Platform/Unicode/CharacterProperties.h"
#include "hermes/Platform/Unicode/CodePointSet.h"

#include "hermes/Regex/RegexBytecode.h"
#include "hermes/Regex/RegexTraits.h"
#include "hermes/Regex/RegexTypes.h"

#include "llvh/ADT/SmallVector.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace hermes {
namespace regex {

class Node;

/// A NodeList is list of Nodes.
using NodeList = std::vector<Node *>;
/// A NodeHolder is list of owned Nodes. Note it is move-only.
using NodeHolder = std::vector<std::unique_ptr<Node>>;

/// The result of Node::addStartSet().
enum class StartSetResult : uint8_t {
  /// Every match of the node consumes input and begins with a code unit of
  /// the set.
  Consumes,
  /// The node can match without consuming input, so what follows it also
  /// contributes to the start set.
  Nullable,
  /// The analysis cannot bound the first code unit: no filter.
  Unknown,
};

/// The nesting depth of node lists at which the start-set and
/// required-literal analyses give up. The node tree has no depth limit
/// (test/hermes/regexp.js:94 nests 50000 groups), so the recursive analyses
/// are bounded instead.
constexpr unsigned kMaxStartSetDepth = 64;

/// A superset of the code units that can begin a match: exact for ASCII
/// code units, and one bit standing for every code unit >= 0x80. Treating
/// every non-ASCII unit alike keeps a /u search from stopping on a low
/// surrogate whose high surrogate it skipped.
class StartSet {
 public:
  /// Add the ASCII code unit \p u.
  inline void addASCII(uint32_t u);

  /// Add every code unit >= 0x80.
  void addNonASCII() {
    nonASCII_ = true;
  }

  /// \return whether the ASCII code unit \p u is in the set.
  inline bool hasASCII(uint32_t u) const;

  /// \return whether the code units >= 0x80 are in the set.
  bool hasNonASCII() const {
    return nonASCII_;
  }

  /// Store this set as the start filter of \p header.
  inline void writeTo(RegexBytecodeHeader &header) const;

 private:
  /// Bit u % 8 of ascii_[u / 8] is set if the ASCII unit u is in the set.
  uint8_t ascii_[16] = {};

  /// Whether every code unit >= 0x80 is in the set.
  bool nonASCII_ = false;
};

void StartSet::addASCII(uint32_t u) {
  assert(u < 128 && "not an ASCII code unit");
  ascii_[u >> 3] |= 1u << (u & 7);
}

bool StartSet::hasASCII(uint32_t u) const {
  assert(u < 128 && "not an ASCII code unit");
  return (ascii_[u >> 3] >> (u & 7)) & 1;
}

void StartSet::writeTo(RegexBytecodeHeader &header) const {
  header.startFlags = StartFilterPresent;
  if (nonASCII_)
    header.startFlags |= StartFilterNonASCII;
  unsigned count = 0;
  uint32_t only = 0;
  for (uint32_t u = 0; u < 128; ++u) {
    if (hasASCII(u)) {
      ++count;
      only = u;
    }
  }
  if (count == 1) {
    header.startFlags |= StartFilterSingleChar;
    header.startChar = static_cast<uint8_t>(only);
  }
  static_assert(
      sizeof(header.startASCII) == sizeof(ascii_), "bitmap size mismatch");
  std::memcpy(header.startASCII, ascii_, sizeof(ascii_));
}

/// \return the rarity ranks of the ASCII code units in typical regex
/// subjects (source code, markup and prose), indexed by code unit; lower is
/// rarer. From rarest to most common:
///   0      control units other than \t, \n and \r, and DEL;
///   1      rare punctuation: ! # $ % & * + ; < = > ? @ [ \ ] ^ ` { | } ~
///   2      uppercase letters;
///   3      digits;
///   4      \t, \n, \r and common punctuation: " ' ( ) , - . / : _
///   5-30   lowercase letters, rarest first by English letter frequency:
///          z q x j k v b p y g f w m u c l d r h s n i o a t e;
///   31     space.
constexpr std::array<uint8_t, 128> makeRequiredLiteralRanks() {
  constexpr const char rarePunctuation[] = "!#$%&*+;<=>?@[\\]^`{|}~";
  constexpr const char commonPunctuation[] = "\t\n\r\"'(),-./:_";
  constexpr const char lowercase[] = "zqxjkvbpygfwmucldrhsnioate";
  static_assert(sizeof(lowercase) == 27, "every lowercase letter once");
  std::array<uint8_t, 128> ranks{};
  for (const char *p = rarePunctuation; *p; ++p)
    ranks[static_cast<uint8_t>(*p)] = 1;
  for (unsigned u = 'A'; u <= 'Z'; ++u)
    ranks[u] = 2;
  for (unsigned u = '0'; u <= '9'; ++u)
    ranks[u] = 3;
  for (const char *p = commonPunctuation; *p; ++p)
    ranks[static_cast<uint8_t>(*p)] = 4;
  for (unsigned i = 0; lowercase[i]; ++i)
    ranks[static_cast<uint8_t>(lowercase[i])] = 5 + i;
  ranks[' '] = 31;
  return ranks;
}

/// The rank table of makeRequiredLiteralRanks().
inline constexpr std::array<uint8_t, 128> kRequiredLiteralRanks =
    makeRequiredLiteralRanks();

/// \return the index of the rarest unit of the nonempty ASCII string \p s by
/// kRequiredLiteralRanks, the first one if several are equally rare.
inline size_t rarestUnitIndex(const std::string &s) {
  assert(!s.empty() && "no unit in an empty string");
  size_t rarest = 0;
  for (size_t i = 1; i < s.size(); ++i) {
    if (kRequiredLiteralRanks[static_cast<uint8_t>(s[i])] <
        kRequiredLiteralRanks[static_cast<uint8_t>(s[rarest])])
      rarest = i;
  }
  return rarest;
}

/// The required-literal analysis of one node list, which the nodes of the
/// list update left to right (Node::scanRequiredLiteral). Every node is one
/// of:
///   - Exact: every match consumes exactly a known ASCII string, which
///     extends the current run (extendRun);
///   - zero-width: it consumes nothing and leaves the run alone;
///   - anything else: it ends the run (endRun), and may offer a literal that
///     every match of it consumes (addCandidate).
/// The best candidate among the runs and the offered literals is the
/// longest; between equal lengths, the one whose rarest unit is rarer, then
/// the earlier one.
class RequiredLiteralScan {
 public:
  /// Append the ASCII code unit \p c to the current run.
  void extendRun(char c) {
    run_ += c;
  }

  /// Append the ASCII string \p s to the current run.
  void extendRun(const std::string &s) {
    run_ += s;
  }

  /// End the current run, making it a candidate: a node that is not Exact.
  inline void endRun();

  /// Offer \p literal, which every match consumes, as a candidate. An empty
  /// \p literal is no candidate.
  inline void addCandidate(const std::string &literal);

  /// \return whether no node of the list ended the run, so that every match
  /// of the list consumes exactly run().
  bool exact() const {
    return exact_;
  }

  /// \return the current run.
  const std::string &run() const {
    return run_;
  }

  /// \return the best candidate, counting the current run; empty if there is
  /// none.
  inline std::string best() const;

 private:
  /// \return whether the candidate \p a is better than the candidate \p b.
  inline static bool isBetter(const std::string &a, const std::string &b);

  /// The run of Exact nodes since the last node that ended it.
  std::string run_;

  /// The best candidate offered so far, not counting run_.
  std::string best_;

  /// Whether no node has ended the run.
  bool exact_ = true;
};

void RequiredLiteralScan::endRun() {
  addCandidate(run_);
  run_.clear();
  exact_ = false;
}

void RequiredLiteralScan::addCandidate(const std::string &literal) {
  if (isBetter(literal, best_))
    best_ = literal;
}

std::string RequiredLiteralScan::best() const {
  return isBetter(run_, best_) ? run_ : best_;
}

bool RequiredLiteralScan::isBetter(const std::string &a, const std::string &b) {
  if (a.size() != b.size())
    return a.size() > b.size();
  return !a.empty() &&
      kRequiredLiteralRanks[static_cast<uint8_t>(a[rarestUnitIndex(a)])] <
      kRequiredLiteralRanks[static_cast<uint8_t>(b[rarestUnitIndex(b)])];
}

/// Store \p literal, an ASCII string that every match consumes, as the
/// required literal of \p header; an empty \p literal stores nothing. A
/// literal longer than kMaxRequiredLength is cut to the window of that many
/// units that places its rarest unit at index kMaxRequiredLength / 2, or as
/// close to it as the ends of the literal allow; every match consumes any
/// substring of \p literal.
inline void writeRequiredLiteral(
    const std::string &literal,
    RegexBytecodeHeader &header) {
  if (literal.empty())
    return;
  const size_t rarest = rarestUnitIndex(literal);
  size_t start = 0;
  if (literal.size() > kMaxRequiredLength) {
    start = std::min(
        rarest - std::min<size_t>(rarest, kMaxRequiredLength / 2),
        literal.size() - kMaxRequiredLength);
  }
  const size_t length =
      std::min<size_t>(literal.size() - start, kMaxRequiredLength);
  header.requiredLength = static_cast<uint8_t>(length);
  header.requiredRareIndex = static_cast<uint8_t>(rarest - start);
  std::memcpy(header.required, literal.data() + start, length);
}

/// Base class representing some part of a compiled regular expression.
/// A Node is part of an expression that knows how to match against a State.
/// There are nodes for Alternations, Literals, etc.
/// Node itself emits nothing; EmptyNode is the concrete empty matcher.
class Node {
 public:
  /// Nodes may not be copied or moved.
  /// They are generally managed via unique_ptr.
  Node(const Node &) = delete;
  Node &operator=(const Node &) = delete;
  Node(Node &&) = delete;
  Node &operator=(Node &&) = delete;

  using CodePoint = uint32_t;
  using CodePointList = llvh::SmallVector<CodePoint, 5>;

  /// Default constructor and destructor.
  Node() = default;
  virtual ~Node() = default;

  /// Compile a list of nodes \p nodes to a bytecode stream \p bcs.
  static void compile(const NodeList &nodes, RegexBytecodeStream &bcs) {
    std::vector<Node *> stack;
    stack.insert(stack.end(), nodes.rbegin(), nodes.rend());
    while (!stack.empty()) {
      if (auto n = stack.back()->emitStep(bcs)) {
        stack.insert(stack.end(), n->rbegin(), n->rend());
      } else {
        stack.pop_back();
      }
    }
  }

  /// \return the match contraints for the list of nodes \p nodes.
  static MatchConstraintSet matchConstraintsForList(const NodeList &nodes) {
    MatchConstraintSet result = 0;
    for (const auto &node : nodes) {
      result |= node->matchConstraints();
    }
    return result;
  }

  /// Reverse the order of the node list \p nodes, and recursively ask each node
  /// to reverse the order of its children.
  inline static void reverseNodeList(NodeList &nodes);

  /// Perform optimizations on the given node list \p nodes, subject to the
  /// given \p flags.
  inline static void
  optimizeNodeList(NodeList &nodes, SyntaxFlags flags, NodeHolder &nodeHolder);

  /// Add to \p set the start sets of the nodes of \p nodes, in order, up to
  /// and including the first node that consumes input. \p depth is the
  /// nesting depth of \p nodes: 0 for the root list.
  /// \return Consumes if a node of the list consumes, Nullable if none
  /// does, Unknown if the analysis gave up.
  inline static StartSetResult
  addStartSetForList(const NodeList &nodes, StartSet &set, unsigned depth);

  /// \return the required-literal analysis of the nodes of \p nodes, whose
  /// nesting depth is \p depth: 0 for the root list. A list nested
  /// kMaxStartSetDepth deep or deeper is not analysed: it ends the run and
  /// offers nothing.
  inline static RequiredLiteralScan scanRequiredLiteralForList(
      const NodeList &nodes,
      unsigned depth);

  /// \return whether the node always matches exactly one character.
  virtual bool matchesExactlyOneCharacter() const {
    return false;
  }

  /// Try to coalesce this node's characters into \p output for merging
  /// adjacent character nodes into a single MatchCharNode.
  /// \p requiredICase constrains which nodes may be coalesced:
  ///   - llvh::None: accept any icase value (used for the first node in a run).
  ///     On success, \p requiredICase is set to this node's icase flag.
  ///   - A bool value: only coalesce if this node's icase flag matches.
  /// \return true if the node was coalesced (characters appended to \p output),
  ///   false if the node cannot be coalesced or has an incompatible icase flag.
  virtual bool tryCoalesceCharacters(
      CodePointList *output,
      llvh::Optional<bool> &requiredICase) const {
    return false;
  }

 protected:
  /// Add to \p set every code unit that can begin a match of this node.
  /// \p depth is the nesting depth of the list holding this node; a node
  /// that descends into a child list passes depth + 1.
  /// \return Nullable if the node can match without consuming input, so
  /// the caller must also add the start set of what follows; Consumes if
  /// every match consumes; Unknown to give up (no filter).
  /// The default is Unknown, so that a node kind that does not override
  /// this disables the filter rather than producing a wrong one.
  virtual StartSetResult addStartSet(StartSet &set, unsigned depth) const {
    return StartSetResult::Unknown;
  }

  /// Add this node to \p scan, the required-literal analysis of the list
  /// holding it, as described at RequiredLiteralScan. \p depth is the
  /// nesting depth of that list; a node that analyses a child list passes
  /// depth + 1. The default ends the run, so that a node kind that does not
  /// override this loses the literal rather than producing a wrong one.
  virtual void scanRequiredLiteral(RequiredLiteralScan &scan, unsigned depth)
      const {
    scan.endRun();
  }

  /// \return the match constraints for this node.
  /// This should be overridden by subclasses to report the constraints for that
  /// node.
  virtual MatchConstraintSet matchConstraints() const {
    return 0;
  }

  /// \return whether this is a goal node.
  virtual bool isGoal() const {
    return false;
  }

  /// \return pointers to the NodeLists contained in this node.
  virtual llvh::SmallVector<NodeList *, 1> getChildren() {
    return {};
  }

  /// Reverse the order of children of this node. The default implementation
  /// does nothing, but nodes which store a child list should reverse the order
  /// of that list and then recurse.
  virtual void reverseChildren() {}

 private:
  /// Emit part of this node into the bytecode compiler \p bcs. This function
  /// will be called repeatedly until it returns a nullptr. This is an
  /// overrideable function - subclasses should override this to emit
  /// node-specific bytecode. The default emits nothing, so that base Node is
  /// just a no-op.
  /// \return a pointer to a node that must be emitted fully before calling
  /// emitStep again. If the returned pointer is null, this node has been fully
  /// emitted and no further calls to emitStep are necessary.
  virtual NodeList *emitStep(RegexBytecodeStream &bcs) {
    return nullptr;
  }
};

/// EmptyNode matches the empty string and emits nothing. A regex's node
/// list starts with one, so that the list is never empty.
class EmptyNode final : public Node {
 protected:
  /// Matching the empty string consumes nothing.
  StartSetResult addStartSet(StartSet &, unsigned) const override {
    return StartSetResult::Nullable;
  }

  /// Zero-width: the run is unchanged.
  void scanRequiredLiteral(RequiredLiteralScan &, unsigned) const override {}
};

/// GoalNode is the terminal Node that represents successful execution.
class GoalNode final : public Node {
 private:
  NodeList *emitStep(RegexBytecodeStream &bcs) override {
    bcs.emit<GoalInsn>();
    return nullptr;
  }

 protected:
  /// Reaching the goal means the list can match the empty string.
  StartSetResult addStartSet(StartSet &, unsigned) const override {
    return StartSetResult::Nullable;
  }

  /// Zero-width: the run is unchanged.
  void scanRequiredLiteral(RequiredLiteralScan &, unsigned) const override {}

  bool isGoal() const override {
    return true;
  }
};

class LoopNode final : public Node {
  using Super = Node;

  /// Minimum required number of executions of the loop.
  uint32_t min_;

  /// Maximum allowed number of executions of the loop.
  /// Invariant: max_ >= min_
  uint32_t max_;

  /// Index of the loop in the regular expression.
  uint32_t loopId_;

  /// First marked subexpression contained in our looped expression.
  uint16_t mexpBegin_;

  /// One past the last marked subexpression contained in our looped expression.
  /// Marked subexpressions are [begin, end).
  uint16_t mexpEnd_;

  /// Whether this loop is greedy.
  bool greedy_;

  /// The expression that gets looped.
  NodeList loopee_;

  /// The constraints on what the loopee can match.
  MatchConstraintSet loopeeConstraints_;

  /// The function to call to emit the end instructions for a loop node. See
  /// emitStep for usage.
  std::function<void()> endLoop_;

 public:
  /// Construct a LoopNode with the given \p loopId.
  /// A successful loop executes at least \p min times but not more than \p max
  /// times. \p greedy controls whether the loop attempts to execute as many
  /// times as possible, or as few as possible.
  /// The marked subexpressions contained within the loop are given by \p
  /// mexpBegin and \p mexpEnd, forming the half-open range [mexpBegin,
  /// mexpEnd). The expression to be looped is given as \p loopee.
  explicit LoopNode(
      uint32_t loopId,
      uint32_t min,
      uint32_t max,
      bool greedy,
      uint16_t mexpBegin,
      uint16_t mexpEnd,
      NodeList loopee)
      : min_(min),
        max_(max),
        loopId_(loopId),
        mexpBegin_(mexpBegin),
        mexpEnd_(mexpEnd),
        greedy_(greedy),
        loopee_(std::move(loopee)),
        loopeeConstraints_(matchConstraintsForList(loopee_)) {}

  /// We inherit the loopee's match constraints unless the loop is optional (min
  /// is 0).
  virtual MatchConstraintSet matchConstraints() const override {
    MatchConstraintSet result = 0;
    if (min_ > 0) {
      result |= loopeeConstraints_;
    }
    return result | Super::matchConstraints();
  }

  virtual llvh::SmallVector<NodeList *, 1> getChildren() override {
    return {&loopee_};
  }

 protected:
  /// The loopee's set is added even for {0}: a superset is safe. The loop is
  /// nullable if it may run zero times or its loopee is nullable.
  StartSetResult addStartSet(StartSet &set, unsigned depth) const override {
    StartSetResult result = addStartSetForList(loopee_, set, depth + 1);
    if (result == StartSetResult::Unknown)
      return result;
    return min_ == 0 ? StartSetResult::Nullable : result;
  }

  /// A loop ends the run. One that runs at least once offers its loopee's
  /// best literal; one that may run zero times offers nothing.
  void scanRequiredLiteral(RequiredLiteralScan &scan, unsigned depth)
      const override {
    scan.endRun();
    if (min_ == 0)
      return;
    scan.addCandidate(scanRequiredLiteralForList(loopee_, depth + 1).best());
  }

  void reverseChildren() override {
    reverseNodeList(loopee_);
  }

 private:
  /// Override of emitStep() to compile our looped expression and add a jump
  /// back to the loop.
  virtual NodeList *emitStep(RegexBytecodeStream &bcs) override {
    if (!endLoop_) {
      // This is the first call to emitStep() for this node, set up the loop
      // node
      auto loopEntryPosition = bcs.currentOffset();
      if (isWidth1Loop()) {
        assert(
            mexpBegin_ == mexpEnd_ &&
            "Width 1 loops should not contain capture groups");
        auto loopInsn = bcs.emit<Width1LoopInsn>();
        loopInsn->loopId = loopId_;
        loopInsn->min = min_;
        loopInsn->max = max_;
        loopInsn->greedy = greedy_;
        endLoop_ = [loopInsn, &bcs]() mutable {
          loopInsn->notTakenTarget = bcs.currentOffset();
        };
      } else if (isSimpleLoop()) {
        auto loopInsn = bcs.emit<BeginSimpleLoopInsn>();
        loopInsn->loopeeConstraints = loopeeConstraints_;
        endLoop_ = [loopInsn, loopEntryPosition, &bcs]() mutable {
          bcs.emit<EndSimpleLoopInsn>()->target = loopEntryPosition;
          loopInsn->notTakenTarget = bcs.currentOffset();
        };
      } else {
        auto loopInsn = bcs.emit<BeginLoopInsn>();
        loopInsn->loopId = loopId_;
        loopInsn->min = min_;
        loopInsn->max = max_;
        loopInsn->mexpBegin = mexpBegin_;
        loopInsn->mexpEnd = mexpEnd_;
        loopInsn->greedy = greedy_;
        loopInsn->loopeeConstraints = loopeeConstraints_;
        endLoop_ = [loopInsn, loopEntryPosition, &bcs]() mutable {
          bcs.emit<EndLoopInsn>()->target = loopEntryPosition;
          loopInsn->notTakenTarget = bcs.currentOffset();
        };
      }
      return &loopee_;
    }
    // This is the second call to emitStep, emit the end instructions and set
    // notTakenTarget.
    endLoop_();
    endLoop_ = nullptr;
    return nullptr;
  }

  // Checks if the loopee always matches exactly one character so that we can
  /// make this a width 1 loop. See BeginWidth1LoopInsn in RegexBytecode.h.
  bool isWidth1Loop() const {
    if (loopee_.size() != 1)
      return false;
    return loopee_[0]->matchesExactlyOneCharacter();
  }

  // Checks if we can make this a "simple" loop. See BeginSimpleLoopInsn
  // in RegexBytecode.h.
  bool isSimpleLoop() const {
    return min_ == 0 && max_ == std::numeric_limits<uint32_t>::max() &&
        mexpBegin_ == mexpEnd_ && greedy_ &&
        (loopeeConstraints_ & MatchConstraintNonEmpty);
  }
};

/// AlternationNode represents a | Node in a regex.
class AlternationNode final : public Node {
  using Super = Node;

  // The alternatives of this alternation.
  // In an expression like /a|b|c/ this vector will contain NodeLists for a, b,
  // and c.
  std::vector<NodeList> alternatives_;
  // Contains the constraints applicable to an element.
  std::vector<MatchConstraintSet> elementConstraints_;
  // Each element i in restConstraints_ contains the constraints applicable to
  // the sublist starting at i. For instance, the first element contains the
  // intersection of the constraints for all nodes, whereas the last element
  // contains the constraint for only that element.
  std::vector<MatchConstraintSet> restConstraints_;
  // Used to keep track of the jump instructions produced while emitting, these
  // jumps need to be set at the end of emitting so the executor can jump
  // directly to the end when a match is found.
  std::vector<RegexBytecodeStream::InstructionWrapper<Jump32Insn>> jumps_;
  // This corresponds to a function that should be called at the start of the
  // next call to emitStep_. It is mostly used as a convenience to keep the
  // logic simpler and to wrap up the state that needs to be preserved between
  // two calls. It returns a boolean corresponding to whether the current call
  // to emitStep is the last.
  std::function<bool()> callNext_;

 public:
  /// Constructor for an Alternation.
  /// Accepts a list of NodeLists in \p alternatives.
  AlternationNode(std::vector<NodeList> alternatives)
      : alternatives_(std::move(alternatives)),
        elementConstraints_(alternatives_.size()),
        restConstraints_(alternatives_.size()) {
    assert(alternatives_.size() > 1 && "Must give at least 2 alternatives");

    jumps_.reserve(alternatives_.size());

    // restConstraints_ needs to be set in reverse order, since each element
    // depends on the element after it.
    elementConstraints_.back() = matchConstraintsForList(alternatives_.back());
    restConstraints_.back() = elementConstraints_.back();

    for (auto i = alternatives_.size() - 1; i-- > 0;) {
      elementConstraints_[i] = matchConstraintsForList(alternatives_[i]);
      restConstraints_[i] = restConstraints_[i + 1] & elementConstraints_[i];
    }
  }

  /// Alternations are constrained by the intersection of all their
  /// alternatives' constraints. This intersection is equal to the first element
  /// in restConstraints.
  virtual MatchConstraintSet matchConstraints() const override {
    return restConstraints_.front() | Super::matchConstraints();
  }

  virtual llvh::SmallVector<NodeList *, 1> getChildren() override {
    llvh::SmallVector<NodeList *, 1> ret;
    ret.reserve(alternatives_.size());
    for (auto &alternative : alternatives_) {
      ret.push_back(&alternative);
    }
    return ret;
  }

  void reverseChildren() override {
    for (auto &alternative : alternatives_) {
      reverseNodeList(alternative);
    }
  }

 protected:
  /// The union over the alternatives. An alternative may be empty (/a|/).
  StartSetResult addStartSet(StartSet &set, unsigned depth) const override {
    StartSetResult result = StartSetResult::Consumes;
    for (const NodeList &alternative : alternatives_) {
      StartSetResult altResult =
          addStartSetForList(alternative, set, depth + 1);
      if (altResult == StartSetResult::Unknown)
        return altResult;
      if (altResult == StartSetResult::Nullable)
        result = StartSetResult::Nullable;
    }
    return result;
  }

  /// An alternation ends the run, and offers a literal only when every
  /// alternative's best literal is that same string.
  void scanRequiredLiteral(RequiredLiteralScan &scan, unsigned depth)
      const override {
    scan.endRun();
    const std::string common =
        scanRequiredLiteralForList(alternatives_.front(), depth + 1).best();
    for (size_t i = 1; i < alternatives_.size(); ++i) {
      if (scanRequiredLiteralForList(alternatives_[i], depth + 1).best() !=
          common)
        return;
    }
    scan.addCandidate(common);
  }

 private:
  virtual NodeList *emitStep(RegexBytecodeStream &bcs) override {
    // Instruction stream looks like:
    //   [Alternation][PrimaryBranch][Jump][SecondaryBranch][...]
    //     |____________________________|____^               ^
    //                                  |____________________|
    // Where the Alternation has a JumpOffset to its secondary branch.

    // Check if the callback is set, if so, call it and check whether this is
    // the last call for emitStep
    if (callNext_ && callNext_()) {
      // This is the last call to emitStep, clean up and return nullptr
      jumps_.clear();
      callNext_ = nullptr;
      return nullptr;
    }
    // Do not emit an alternation instruction for the very last alternative
    // because it is simply the secondary option of the penultimate
    // alternative. Note that jumps_.size() here is used to tell us how many
    // times this function has already been called
    if (jumps_.size() < alternatives_.size() - 1) {
      auto altInsn = bcs.emit<AlternationInsn>();
      altInsn->primaryConstraints = elementConstraints_[jumps_.size()];
      altInsn->secondaryConstraints = restConstraints_[jumps_.size() + 1];
      callNext_ = [this, altInsn, &bcs]() mutable {
        jumps_.push_back(bcs.emit<Jump32Insn>());
        altInsn->secondaryBranch = bcs.currentOffset();
        return false;
      };
      return &alternatives_[jumps_.size()];
    }
    // If the program reaches here, it means that the current call to emitStep
    // is for the last alternative. On the next call, it should just clean
    // things up and return.
    callNext_ = [this, &bcs]() mutable {
      // Set the jump instruction for every
      // alternation to jump to the end of the block.
      for (auto &jump : jumps_) {
        jump->target = bcs.currentOffset();
      }
      return true;
    };
    return &alternatives_.back();
  }
};

/// MarkedSubexpressionNode is a capture group.
class MarkedSubexpressionNode final : public Node {
  using Super = Node;

  // The contents of our expression.
  NodeList contents_;

  // Match constraints for our contents.
  MatchConstraintSet contentsConstraints_;

  // The index of the marked subexpression.
  uint16_t mexp_;

  // Whether to emit the beginning or the end in emitStep
  bool emitEnd_ = false;

 public:
  explicit MarkedSubexpressionNode(NodeList contents, uint16_t mexp)
      : contents_(std::move(contents)),
        contentsConstraints_(matchConstraintsForList(contents_)),
        mexp_(mexp) {}

  void reverseChildren() override {
    reverseNodeList(contents_);
  }

  virtual llvh::SmallVector<NodeList *, 1> getChildren() override {
    return {&contents_};
  }

  virtual MatchConstraintSet matchConstraints() const override {
    return contentsConstraints_ | Super::matchConstraints();
  }

 protected:
  /// A capture group matches what its contents match.
  StartSetResult addStartSet(StartSet &set, unsigned depth) const override {
    return addStartSetForList(contents_, set, depth + 1);
  }

  /// A group whose contents are all Exact or zero-width is Exact: it extends
  /// the run with what its contents consume. Otherwise it ends the run and
  /// offers its contents' best literal.
  void scanRequiredLiteral(RequiredLiteralScan &scan, unsigned depth)
      const override {
    RequiredLiteralScan contents =
        scanRequiredLiteralForList(contents_, depth + 1);
    if (contents.exact()) {
      scan.extendRun(contents.run());
    } else {
      scan.endRun();
      scan.addCandidate(contents.best());
    }
  }

 private:
  virtual NodeList *emitStep(RegexBytecodeStream &bcs) override {
    if (!emitEnd_) {
      bcs.emit<BeginMarkedSubexpressionInsn>()->mexp = mexp_;
      emitEnd_ = true;
      return &contents_;
    }
    emitEnd_ = false;
    bcs.emit<EndMarkedSubexpressionInsn>()->mexp = mexp_;
    return nullptr;
  }
};

/// BackRefNode represents a backreference node.
class BackRefNode final : public Node {
  /// The referenced capture groups, normally just one. \k<name> holds several
  /// when the name is shared by several mutually exclusive capture groups
  /// (ES2025 duplicate named capture groups).
  llvh::SmallVector<uint16_t, 1> mexps_;

  /// Whether the ignoreCase flag is set.
  bool icase_;

 public:
  explicit BackRefNode(unsigned mexp, bool icase) : icase_(icase) {
    mexps_.push_back(mexp);
  }

  /// Refer to every capture group sharing one name, given their match array
  /// indices \p matchIndices, as stored in the group name mapping. A match
  /// array index is one more than the group's zero-based mexp, because index 0
  /// of the match array holds the entire match. This function subtracts the 1
  /// itself, so callers pass the indices unchanged.
  void setBackRefs(llvh::ArrayRef<uint32_t> matchIndices) {
    assert(
        !matchIndices.empty() &&
        "backreference must reference a capture group");
    mexps_.clear();
    mexps_.reserve(matchIndices.size());
    for (uint32_t matchIndex : matchIndices) {
      assert(matchIndex > 0 && "match array index 0 is the entire match");
      mexps_.push_back(static_cast<uint16_t>(matchIndex - 1));
    }
  }

 protected:
  /// A back-reference can repeat text captured inside a lookahead, e.g.
  /// /(?=(a))\1/, so its first unit is unknown.
  StartSetResult addStartSet(StartSet &, unsigned) const override {
    return StartSetResult::Unknown;
  }

 private:
  virtual NodeList *emitStep(RegexBytecodeStream &bcs) override {
    // At most one of the groups sharing a name can have participated, and a
    // backreference to one that did not matches the empty string, so a
    // reference to several groups is just a reference to each in turn.
    for (uint16_t mexp : mexps_) {
      if (icase_)
        bcs.emit<BackRefICaseInsn>()->mexp = mexp;
      else
        bcs.emit<BackRefInsn>()->mexp = mexp;
    }
    return nullptr;
  }
};

/// WordBoundaryNode represents a \b or \B assertion in a regex.
class WordBoundaryNode final : public Node {
  using Super = Node;

  /// Whether the boundary is inverted (\B instead of \b).
  bool invert_;

  /// Whether the ignoreCase flag is set.
  bool icase_;

 public:
  WordBoundaryNode(bool invert, bool icase) : invert_(invert), icase_(icase) {}

 protected:
  /// A zero-width assertion consumes nothing.
  StartSetResult addStartSet(StartSet &, unsigned) const override {
    return StartSetResult::Nullable;
  }

  /// Zero-width: the run is unchanged.
  void scanRequiredLiteral(RequiredLiteralScan &, unsigned) const override {}

 private:
  virtual NodeList *emitStep(RegexBytecodeStream &bcs) override {
    if (icase_)
      bcs.emit<WordBoundaryICaseInsn>()->invert = invert_;
    else
      bcs.emit<WordBoundaryInsn>()->invert = invert_;
    return nullptr;
  }
};

/// LeftAnchorNode is a ^: anchors at the beginning of a line.
class LeftAnchorNode final : public Node {
  using Super = Node;

  bool multiline_;

 public:
  LeftAnchorNode(bool multiline) : multiline_(multiline) {}

  virtual MatchConstraintSet matchConstraints() const override {
    MatchConstraintSet result = 0;
    // We are anchored at the start, unless we are multiline, in which case we
    // can match after a newline.
    if (!multiline_) {
      result |= MatchConstraintAnchoredAtStart;
    }
    return result | Super::matchConstraints();
  }

 protected:
  /// A zero-width assertion consumes nothing.
  StartSetResult addStartSet(StartSet &, unsigned) const override {
    return StartSetResult::Nullable;
  }

  /// Zero-width: the run is unchanged.
  void scanRequiredLiteral(RequiredLiteralScan &, unsigned) const override {}

 private:
  virtual NodeList *emitStep(RegexBytecodeStream &bcs) override {
    if (multiline_)
      bcs.emit<LeftAnchorMultilineInsn>();
    else
      bcs.emit<LeftAnchorInsn>();
    return nullptr;
  }
};

/// RightAnchorNode is regex $: anchors at end of the line.
class RightAnchorNode : public Node {
  using Super = Node;

  bool multiline_;

 public:
  RightAnchorNode(bool multiline) : multiline_(multiline) {}

 protected:
  /// A zero-width assertion consumes nothing.
  StartSetResult addStartSet(StartSet &, unsigned) const override {
    return StartSetResult::Nullable;
  }

  /// Zero-width: the run is unchanged.
  void scanRequiredLiteral(RequiredLiteralScan &, unsigned) const override {}

 private:
  virtual NodeList *emitStep(RegexBytecodeStream &bcs) override {
    if (multiline_)
      bcs.emit<RightAnchorMultilineInsn>();
    else
      bcs.emit<RightAnchorInsn>();
    return nullptr;
  }
};

/// MatchAny is a .: matches any character (including newlines iff the dotAll
/// flag is set).
class MatchAnyNode final : public Node {
  using Super = Node;
  bool unicode_;
  bool dotAll_;

 public:
  /// Construct a MatchAny.
  /// If \p unicode is set, emit bytecode that treats surrogate pairs as a
  /// single character.
  /// If \p dotAll is set, match newlines. Otherwise, don't match newlines.
  explicit MatchAnyNode(bool dotAll, bool unicode)
      : unicode_(unicode), dotAll_(dotAll) {}

  virtual MatchConstraintSet matchConstraints() const override {
    return MatchConstraintNonEmpty | Super::matchConstraints();
  }

  virtual bool matchesExactlyOneCharacter() const override {
    // In Unicode we may match a surrogate pair.
    return !unicode_;
  }

 protected:
  /// Without dotAll, '.' rejects the line terminators: 0x0A and 0x0D in
  /// ASCII, U+2028 and U+2029 beyond (Executor.cpp isLineTerminator).
  StartSetResult addStartSet(StartSet &set, unsigned) const override {
    for (uint32_t u = 0; u < 128; ++u) {
      if (dotAll_ || (u != u'\n' && u != u'\r'))
        set.addASCII(u);
    }
    set.addNonASCII();
    return StartSetResult::Consumes;
  }

 private:
  virtual NodeList *emitStep(RegexBytecodeStream &bcs) override {
    if (unicode_) {
      if (dotAll_) {
        bcs.emit<U16MatchAnyInsn>();
      } else {
        bcs.emit<U16MatchAnyButNewlineInsn>();
      }
    } else {
      if (dotAll_) {
        bcs.emit<MatchAnyInsn>();
      } else {
        bcs.emit<MatchAnyButNewlineInsn>();
      }
    }
    return nullptr;
  }
};

/// Add to \p set the code units that can begin a match of the character \p c,
/// as matched by a MatchChar instruction with the given \p icase and \p unicode
/// flags. When \p icase is set, \p c must already be canonical.
inline void
addCharToStartSet(uint32_t c, bool icase, bool unicode, StartSet &set) {
  if (!isASCII(c)) {
    // An astral character starts with its high surrogate, a lone
    // surrogate is non-ASCII, and no ASCII unit canonicalizes to a
    // non-ASCII character.
    set.addNonASCII();
  } else if (!icase) {
    set.addASCII(c);
  } else {
    // Every ASCII unit the executor accepts for c: u == c or
    // canonicalize(u) == c (MatchCharICase8, MatchNCharICase8).
    for (uint32_t u = 0; u < 128; ++u) {
      if (u == c || UTF16RegexTraits::canonicalize(u, unicode) == c)
        set.addASCII(u);
    }
    // Under /iu, U+017F and U+212A canonicalize to 's' and 'k'. Setting
    // the bit for every /iu character is a deliberate superset.
    if (unicode)
      set.addNonASCII();
  }
}

/// MatchChar matches one or more characters, specified as a parameter to the
/// constructor.
class MatchCharNode final : public Node {
  using Super = Node;
  using Super::CodePointList;

  /// The minimum number of characters we will output in a MatchCharN
  /// instruction.
  static constexpr size_t kMinMatchCharNCount = 3;

  /// The maximum number of characters supported in a MatchCharN instruction.
  static constexpr size_t kMaxMatchCharNCount = UINT8_MAX;

  // The code points we wish to match against.
  CodePointList chars_;

  /// Whether we are case insensitive (true) or case sensitive (false).
  const bool icase_;

  /// Whether the unicode flag is set.
  const bool unicode_;

 public:
  MatchCharNode(CodePointList chars, bool icase, bool unicode)
      : chars_(std::move(chars)), icase_(icase), unicode_(unicode) {}

  virtual MatchConstraintSet matchConstraints() const override {
    MatchConstraintSet result = MatchConstraintNonEmpty;
    // If our character is not ASCII, then we cannot match pure-ASCII strings.
    if (!std::all_of(chars_.begin(), chars_.end(), isASCII)) {
      result |= MatchConstraintNonASCII;
    }
    return result | Super::matchConstraints();
  }

  void reverseChildren() override {
    std::reverse(chars_.begin(), chars_.end());
  }

  bool tryCoalesceCharacters(
      CodePointList *output,
      llvh::Optional<bool> &requiredICase) const override {
    if (requiredICase.hasValue() && *requiredICase != icase_)
      return false;
    output->append(chars_.begin(), chars_.end());
    requiredICase = icase_;
    return true;
  }

  /// \return whether matching the code point \p cp may require
  /// decoding a surrogate pair from the input string.
  bool mayRequireDecodingSurrogatePair(uint32_t cp) const {
    if (!isMemberOfBMP(cp)) {
      return true;
    }
    if (unicode_ && (isHighSurrogate(cp) || isLowSurrogate(cp))) {
      // We have been asked to emit a literal surrogate into a Unicode string.
      // This can only match against an unpaired surrogate in the input string.
      // Thus ensure we emit a full 32 bit match, so that we decode surrogate
      // pairs from the input.
      return true;
    }
    return false;
  }

 protected:
  /// The first unit of a match is the first unit of chars_[0], which is
  /// already canonical when icase_ (Regex::pushChar).
  StartSetResult addStartSet(StartSet &set, unsigned) const override {
    assert(!chars_.empty() && "MatchCharNode without characters");
    addCharToStartSet(chars_.front(), icase_, unicode_, set);
    return StartSetResult::Consumes;
  }

  /// Each character in turn: a case-sensitive ASCII character extends the
  /// run (the executor compares it with one code unit for equality); any
  /// other character ends it.
  void scanRequiredLiteral(RequiredLiteralScan &scan, unsigned) const override {
    for (CodePoint c : chars_) {
      if (!icase_ && isASCII(c))
        scan.extendRun(static_cast<char>(c));
      else
        scan.endRun();
    }
  }

  virtual bool matchesExactlyOneCharacter() const override {
    // If our character is astral it will need to match a surrogate pair, which
    // requires two characters.
    return chars_.size() == 1 &&
        !mayRequireDecodingSurrogatePair(chars_.front());
  }

  /// Emit a list of ASCII characters into bytecode stream \p bcs.
  void emitASCIIList(llvh::ArrayRef<CodePoint> chars, RegexBytecodeStream &bcs)
      const {
    assert(
        std::all_of(chars.begin(), chars.end(), isASCII) &&
        "All characters should be ASCII");

    // Output groups of at least kMinMatchCharNCount, but no more than
    // kMaxMatchCharNCount.
    auto remaining = chars;
    while (remaining.size() >= kMinMatchCharNCount) {
      size_t groupLen = std::min((size_t)kMaxMatchCharNCount, remaining.size());
      auto group = remaining.take_front(groupLen);
      remaining = remaining.drop_front(groupLen);

      if (icase_) {
        bcs.emit<MatchNCharICase8Insn>()->charCount = groupLen;
      } else {
        bcs.emit<MatchNChar8Insn>()->charCount = groupLen;
      }
      for (char c : group) {
        bcs.emitChar8(c);
      }
    }

    // Output any remaining as individual characters.
    for (CodePoint c : remaining) {
      if (icase_) {
        bcs.emit<MatchCharICase8Insn>()->c = c;
      } else {
        bcs.emit<MatchChar8Insn>()->c = c;
      }
    }
  }

  /// Emit a list of non-ASCII characters into bytecode stream \p bcs.
  void emitNonASCIIList(
      llvh::ArrayRef<CodePoint> chars,
      RegexBytecodeStream &bcs) const {
    for (uint32_t c : chars) {
      if (mayRequireDecodingSurrogatePair(c)) {
        if (icase_) {
          bcs.emit<U16MatchCharICase32Insn>()->c = c;
        } else {
          bcs.emit<U16MatchChar32Insn>()->c = c;
        }
      } else {
        if (icase_) {
          bcs.emit<MatchCharICase16Insn>()->c = c;
        } else {
          bcs.emit<MatchChar16Insn>()->c = c;
        }
      }
    }
  }

 private:
  virtual NodeList *emitStep(RegexBytecodeStream &bcs) override {
    llvh::ArrayRef<CodePoint> remaining{chars_};
    while (!remaining.empty()) {
      // Output any run (possibly empty) of ASCII chars.
      auto asciis = remaining.take_while(isASCII);
      emitASCIIList(asciis, bcs);
      remaining = remaining.drop_front(asciis.size());

      // Output any run (possibly empty) of non-ASCII chars.
      auto nonAsciis = remaining.take_until(isASCII);
      emitNonASCIIList(nonAsciis, bcs);
      remaining = remaining.drop_front(nonAsciis.size());
    }
    return nullptr;
  }
};

// BracketNode represents a character class: /[a-zA-Z]/...
template <class Traits>
class BracketNode : public Node {
  using Super = Node;
  using Super::CodePoint;

  const Traits &traits_;
  CodePointSet codePointSet_;
  std::vector<CharacterClass> classes_;
  bool negate_;
  bool icase_;
  bool unicode_;

  /// \return whether this bracket can match an ASCII character.
  bool canMatchASCII() const {
    // Note we don't have to be concerned with case-insensitive ranges here,
    // except in the Unicode path.
    // The ES canonicalize() function disallows non-ASCII characters
    // from being canonicalized to ASCII. That is, a non-ASCII character in a
    // regexp may never match an ASCII input character even in a
    // case-insensitive regex, unless the unicode flag is set.
    // If we are case-sensitive and unicode, just pessimistically return true.
    if (icase_ && unicode_)
      return true;

    // If we are negated, look only for the range [0, 127] in ranges. We don't
    // bother to check for the more elaborate cases.
    if (negate_) {
      for (const CodePointRange &range : codePointSet_.ranges()) {
        if (range.first == 0 && range.length > 127) {
          // We are an inverted class containing the range [0, 127] or a
          // super-range; we cannot match ASCII.
          return false;
        }
      }
      return true;
    } else {
      // Not negated.
      // All character classes \w, etc. can match ASCII. Also check for
      // singletons.
      if (!classes_.empty())
        return true;

      // Check ranges. It is sufficient to check the start of the range; the end
      // is necessarily larger than the start, so the end cannot be ASCII unless
      // the start is.
      for (const CodePointRange &range : codePointSet_.ranges()) {
        if (isASCII(range.first))
          return true;
      }

      // None of our components can match ASCII.
      return false;
    }
  }

  /// \return the code point set this bracket emits: the parsed set, closed
  /// under canonical equivalence when icase_. emitStep() and addStartSet()
  /// both use it, so they cannot diverge. \p storage holds the canonicalized
  /// set when icase_, and must outlive the returned reference.
  const CodePointSet &emittedCodePointSet(CodePointSet &storage) const {
    if (!icase_) {
      return codePointSet_;
    }
    storage = makeCanonicallyEquivalent(codePointSet_, unicode_);
    return storage;
  }

  /// Helper implementation of emit(). Given that we have emitted an instruction
  /// \p insn (which is either BracketInsn or U16BracketInsn), emit our bracket
  /// ranges and populate the instruction's fields.
  template <typename Insn>
  void populateInstruction(RegexBytecodeStream &bcs, Insn insn) const {
    insn->negate = negate_;
    for (CharacterClass cc : classes_) {
      if (!cc.inverted_) {
        insn->positiveCharClasses |= cc.type_;
      } else {
        insn->negativeCharClasses |= cc.type_;
      }
    }

    CodePointSet storage;
    const CodePointSet &cps = emittedCodePointSet(storage);
    for (const CodePointRange &range : cps.ranges()) {
      assert(range.length > 0 && "Ranges should never be empty");
      bcs.emitBracketRange(
          BracketRange32{range.first, range.first + range.length - 1});
    }
    insn->rangeCount = cps.ranges().size();
  }

 public:
  BracketNode(const Traits &traits, bool negate, bool icase, bool unicode)
      : traits_(traits), negate_(negate), icase_(icase), unicode_(unicode) {}

  void addChar(CodePoint c) {
    codePointSet_.add(c);
  }

  void addRange(CodePoint a, CodePoint b) {
    assert(a <= b && "Invalid range");
    uint32_t length = b - a + 1;
    codePointSet_.add(CodePointRange{a, length});
  }

  /// Add every code point in \p set to this bracket.
  void addCodePointSet(const CodePointSet &set) {
    for (const CodePointRange &range : set.ranges()) {
      codePointSet_.add(range);
    }
  }

  void addClass(CharacterClass cls) {
    classes_.push_back(cls);
  }

  void addCodePointRanges(
      llvh::ArrayRef<UnicodeRangePoolRef> rangeArray,
      bool inverted = false) {
    addRangeArrayPoolToBracket(&codePointSet_, rangeArray, inverted);
  }

  virtual MatchConstraintSet matchConstraints() const override {
    MatchConstraintSet result = 0;
    if (!canMatchASCII())
      result |= MatchConstraintNonASCII;

    if (!(codePointSet_.ranges().empty() && classes_.empty()))
      result |= MatchConstraintNonEmpty;

    return result | Super::matchConstraints();
  }

  virtual bool matchesExactlyOneCharacter() const override {
    // A unicode bracket may match a surrogate pair.
    return !unicode_;
  }

 protected:
  /// The ASCII bits are the executor's own answers: bracketMatchesCodePoint
  /// on the emitted ranges. Non-ASCII units are a superset: they are in the
  /// set unless the bracket is not negated, has no class other than a
  /// positive \d, and has no emitted range reaching 0x80.
  StartSetResult addStartSet(StartSet &set, unsigned) const override {
    CodePointSet storage;
    const CodePointSet &cps = emittedCodePointSet(storage);
    llvh::SmallVector<BracketRange32, 8> ranges;
    for (const CodePointRange &range : cps.ranges())
      ranges.push_back(
          BracketRange32{range.first, range.first + range.length - 1});
    uint8_t positive = 0;
    uint8_t negative = 0;
    for (CharacterClass cc : classes_) {
      if (cc.inverted_)
        negative |= cc.type_;
      else
        positive |= cc.type_;
    }
    for (uint32_t u = 0; u < 128; ++u) {
      if (bracketMatchesCodePoint(
              traits_,
              positive,
              negative,
              negate_,
              ranges,
              u,
              icase_,
              unicode_))
        set.addASCII(u);
    }
    if (negate_ || negative != 0 ||
        (positive & ~uint8_t(CharacterClass::Digits)) != 0 ||
        (!cps.ranges().empty() && cps.end() > 0x80))
      set.addNonASCII();
    return StartSetResult::Consumes;
  }

  /// A case-sensitive, non-negated bracket without classes whose only member
  /// is an ASCII code unit is Exact: it extends the run with that unit. Any
  /// other bracket ends the run.
  void scanRequiredLiteral(RequiredLiteralScan &scan, unsigned) const override {
    const auto ranges = codePointSet_.ranges();
    if (!icase_ && !negate_ && classes_.empty() && ranges.size() == 1 &&
        ranges.front().length == 1 && isASCII(ranges.front().first))
      scan.extendRun(static_cast<char>(ranges.front().first));
    else
      scan.endRun();
  }

 private:
  virtual NodeList *emitStep(RegexBytecodeStream &bcs) override {
    if (unicode_) {
      if (icase_)
        populateInstruction(bcs, bcs.emit<U16BracketICaseInsn>());
      else
        populateInstruction(bcs, bcs.emit<U16BracketInsn>());
    } else {
      if (icase_)
        populateInstruction(bcs, bcs.emit<BracketICaseInsn>());
      else
        populateInstruction(bcs, bcs.emit<BracketInsn>());
    }
    return nullptr;
  }
};

/// StringSetNode matches one of a set of strings, longest first, as required
/// for the strings of a UnicodeSets character class (ES2024 22.2.2.7
/// CompileAtom, "Atom :: CharacterClass"). Properties of strings such as
/// \p{RGI_Emoji} contain thousands of strings, so rather than an alternation
/// with one alternative per string, the strings are compiled to the minimal
/// deterministic automaton accepting them: a trie in which identical subtrees,
/// such as the skin tone and ZWJ tails shared by many emoji, are merged.
///
/// Matching the automaton is equivalent to trying the strings longest first.
/// Two strings can only both match at a position if one is a prefix of the
/// other in the direction of matching. They then share the path of the shorter
/// one, at whose end the longer one continues along an edge, and every edge of
/// a state is tried before accepting there. Strings which are not prefix
/// related never compete, so the order of the edges does not matter. Inside a
/// lookbehind, where the input is read backwards, the automaton is built from
/// the reversed strings so that this still holds.
class StringSetNode final : public Node {
  using Super = Node;

  /// The strings to match: sorted, without duplicates, nonempty, and already
  /// case folded if icase_ is set.
  std::vector<std::u32string> strings_;

  /// Whether we are case insensitive.
  const bool icase_;

  /// Whether the input is read forwards, i.e. we are not in a lookbehind.
  bool forwards_ = true;

  /// A state of the automaton.
  struct State {
    /// Whether a string ends in this state.
    bool accepting = false;

    /// The outgoing edges as (code point, target state), sorted by code point.
    std::vector<std::pair<uint32_t, uint32_t>> edges;

    bool operator<(const State &other) const {
      return std::tie(accepting, edges) <
          std::tie(other.accepting, other.edges);
    }
  };

  /// An outgoing transition of a state as emitted: a set of code points, any
  /// of which leads to the state \c target.
  struct Transition {
    CodePointSet chars;
    uint32_t target;
  };

  /// Target used for jumps to the end of the node.
  static constexpr uint32_t kExit = UINT32_MAX;

 public:
  StringSetNode(std::vector<std::u32string> strings, bool icase)
      : strings_(std::move(strings)), icase_(icase) {
    assert(!strings_.empty() && "StringSetNode without strings");
    assert(
        std::is_sorted(strings_.begin(), strings_.end()) &&
        std::adjacent_find(strings_.begin(), strings_.end()) ==
            strings_.end() &&
        "Strings must be sorted and unique");
    assert(
        std::none_of(
            strings_.begin(),
            strings_.end(),
            [](const std::u32string &str) { return str.empty(); }) &&
        "Strings must be nonempty");
  }

  virtual MatchConstraintSet matchConstraints() const override {
    MatchConstraintSet result = MatchConstraintNonEmpty;
    // If every string has a non-ASCII character, then we cannot match
    // pure-ASCII strings.
    auto hasNonASCII = [](const std::u32string &str) {
      return std::any_of(
          str.begin(), str.end(), [](char32_t c) { return !isASCII(c); });
    };
    if (std::all_of(strings_.begin(), strings_.end(), hasNonASCII))
      result |= MatchConstraintNonASCII;
    return result | Super::matchConstraints();
  }

  void reverseChildren() override {
    forwards_ = !forwards_;
  }

 protected:
  /// The union of the start sets of the first characters of the strings.
  StartSetResult addStartSet(StartSet &set, unsigned) const override {
    // The start set describes the first code unit of a forwards match.
    if (!forwards_)
      return StartSetResult::Unknown;
    for (size_t i = 0; i < strings_.size(); ++i) {
      // The strings are sorted, so equal first characters are adjacent.
      char32_t c = strings_[i].front();
      if (i == 0 || strings_[i - 1].front() != c)
        addCharToStartSet(c, icase_, /*unicode*/ true, set);
    }
    return StartSetResult::Consumes;
  }

 private:
  /// \return the states of the minimal automaton accepting the strings, read
  /// in the direction of matching. The start state is the first one. Some of
  /// the returned states are unreachable, having been merged into equivalent
  /// ones.
  std::vector<State> buildAutomaton() const {
    const std::vector<std::u32string> *words = &strings_;
    std::vector<std::u32string> reversed;
    if (!forwards_) {
      reversed = strings_;
      for (std::u32string &str : reversed)
        std::reverse(str.begin(), str.end());
      std::sort(reversed.begin(), reversed.end());
      words = &reversed;
    }

    // Build the minimal automaton incrementally from the sorted words (Daciuk
    // et al., "Incremental Construction of Minimal Acyclic Finite-State
    // Automata"). Once a word has been added, the states only reachable
    // through the part of it not shared with the next word are complete, and
    // are replaced by an equivalent registered state or registered, deepest
    // first so that their own targets are already canonical.
    std::vector<State> states(1);
    std::map<State, uint32_t> registry;
    // path[i] is the state reached by the first i code points of the last
    // added word.
    std::vector<uint32_t> path{0};
    auto minimizeBelow = [&](size_t depth) {
      while (path.size() > depth + 1) {
        uint32_t state = path.back();
        path.pop_back();
        auto inserted = registry.emplace(states[state], state);
        if (!inserted.second)
          states[path.back()].edges.back().second = inserted.first->second;
      }
    };
    const std::u32string *prev = nullptr;
    for (const std::u32string &word : *words) {
      size_t common = 0;
      if (prev) {
        while (common < prev->size() && common < word.size() &&
               (*prev)[common] == word[common])
          ++common;
      }
      minimizeBelow(common);
      for (size_t i = common; i < word.size(); ++i) {
        uint32_t next = states.size();
        states.emplace_back();
        states[path.back()].edges.emplace_back(word[i], next);
        path.push_back(next);
      }
      states[path.back()].accepting = true;
      prev = &word;
    }
    minimizeBelow(0);
    return states;
  }

  /// Emit an instruction matching the character \p c into \p bcs.
  void emitChar(uint32_t c, RegexBytecodeStream &bcs) const {
    if (isASCII(c)) {
      if (icase_)
        bcs.emit<MatchCharICase8Insn>()->c = c;
      else
        bcs.emit<MatchChar8Insn>()->c = c;
    } else if (isMemberOfBMP(c) && !isHighSurrogate(c) && !isLowSurrogate(c)) {
      if (icase_)
        bcs.emit<MatchCharICase16Insn>()->c = c;
      else
        bcs.emit<MatchChar16Insn>()->c = c;
    } else {
      // Astral characters and lone surrogates need surrogate pair decoding,
      // see MatchCharNode::mayRequireDecodingSurrogatePair().
      if (icase_)
        bcs.emit<U16MatchCharICase32Insn>()->c = c;
      else
        bcs.emit<U16MatchChar32Insn>()->c = c;
    }
  }

  /// Emit an instruction matching any character of \p chars into \p bcs.
  void emitChars(const CodePointSet &chars, RegexBytecodeStream &bcs) const {
    auto ranges = chars.ranges();
    if (ranges.size() == 1 && ranges.front().length == 1) {
      emitChar(ranges.front().first, bcs);
      return;
    }
    // A bracket does not canonicalize its ranges, so case insensitive
    // transitions always hold a single character.
    assert(!icase_ && "Case insensitive transitions cannot be merged");
    auto insn = bcs.emit<U16BracketInsn>();
    for (const CodePointRange &range : ranges) {
      bcs.emitBracketRange(
          BracketRange32{range.first, range.first + range.length - 1});
    }
    insn->rangeCount = ranges.size();
  }

  virtual NodeList *emitStep(RegexBytecodeStream &bcs) override {
    std::vector<State> states = buildAutomaton();

    // Group the edges of each state by target, so that each group can be
    // matched by a single bracket. The groups are disjoint, so their order
    // does not matter.
    std::vector<std::vector<Transition>> transitions(states.size());
    for (size_t s = 0; s < states.size(); ++s) {
      for (const auto &edge : states[s].edges) {
        auto it = std::find_if(
            transitions[s].begin(),
            transitions[s].end(),
            [&](const Transition &t) { return t.target == edge.second; });
        if (icase_ || it == transitions[s].end()) {
          transitions[s].push_back(Transition{CodePointSet{}, edge.second});
          it = transitions[s].end() - 1;
        }
        it->chars.add(edge.first);
      }
    }

    // Lay out the reachable states depth first, placing the target of a
    // state's last transition right after it when possible, so that the jump
    // to it can be omitted.
    std::vector<uint32_t> order;
    {
      std::vector<bool> placed(states.size());
      std::vector<uint32_t> stack{0};
      while (!stack.empty()) {
        uint32_t s = stack.back();
        stack.pop_back();
        if (placed[s])
          continue;
        placed[s] = true;
        order.push_back(s);
        for (const Transition &t : transitions[s])
          stack.push_back(t.target);
      }
    }

    // Each state is emitted as an alternation over its transitions, followed
    // by acceptance (a jump to the end of the node) if a string ends there:
    //   [Alternation][match t0][Jump s0][Alternation][match t1][Jump s1]...
    // where each Alternation's secondary branch is the next Alternation.
    std::vector<RegexInstrOffset> offsets(states.size());
    std::vector<std::pair<
        RegexBytecodeStream::InstructionWrapper<Jump32Insn>,
        uint32_t>>
        jumps;
    for (size_t k = 0; k < order.size(); ++k) {
      uint32_t s = order[k];
      uint32_t next = k + 1 < order.size() ? order[k + 1] : kExit;
      offsets[s] = bcs.currentOffset();
      const std::vector<Transition> &ts = transitions[s];
      size_t count = ts.size() + (states[s].accepting ? 1 : 0);
      for (size_t i = 0; i < count; ++i) {
        bool last = i + 1 == count;
        llvh::Optional<RegexBytecodeStream::InstructionWrapper<AlternationInsn>>
            alt;
        if (!last)
          alt.emplace(bcs.emit<AlternationInsn>());
        uint32_t target = kExit;
        if (i < ts.size()) {
          emitChars(ts[i].chars, bcs);
          target = ts[i].target;
        }
        if (!last || target != next)
          jumps.emplace_back(bcs.emit<Jump32Insn>(), target);
        if (alt)
          (*alt)->secondaryBranch = bcs.currentOffset();
      }
    }
    RegexInstrOffset exit = bcs.currentOffset();
    for (auto &jump : jumps)
      jump.first->target = jump.second == kExit ? exit : offsets[jump.second];
    return nullptr;
  }
};

/// Node for lookaround assertions like (?=...) and (?!...)
class LookaroundNode : public Node {
  using Super = Node;

  /// The contained expression representing our lookaround assertion.
  NodeList exp_;

  /// Match constraints for our contained expression.
  MatchConstraintSet expConstraints_;

  /// Whether the lookaround assertion is negative (?!) or positive (?=).
  const bool invert_;

  /// Whether the lookaround is forwards (true) or backwards (false).
  const bool forwards_;

  /// The marked subexpressions contained within this lookaround.
  uint16_t mexpBegin_;
  uint16_t mexpEnd_;

  /// Callback to emit the end of a lookaround instruction
  std::function<void()> endLookaround_;

 public:
  LookaroundNode(
      NodeList exp,
      uint16_t mexpBegin,
      uint16_t mexpEnd,
      bool invert,
      bool forwards)
      : exp_(std::move(exp)),
        expConstraints_(matchConstraintsForList(exp_)),
        invert_(invert),
        forwards_(forwards),
        mexpBegin_(mexpBegin),
        mexpEnd_(mexpEnd) {
    // Clear AnchoredAtStart for lookbehind assertions.
    // For example:
    //    /(?<=^abc)def/.exec("abcdef")
    // this matches the substring "def", even though that substring is not
    // anchored at the start.
    if (!forwards_) {
      expConstraints_ &= ~MatchConstraintAnchoredAtStart;
    }
  }

  virtual MatchConstraintSet matchConstraints() const override {
    // Positive lookarounds apply their match constraints.
    // e.g. if our assertion is anchored at the start, so are we.
    MatchConstraintSet result = 0;
    if (!invert_) {
      result |= expConstraints_;
    }
    // Lookarounds match an empty string even if their contents do not.
    result &= ~MatchConstraintNonEmpty;
    return result | Super::matchConstraints();
  }

  virtual llvh::SmallVector<NodeList *, 1> getChildren() override {
    return {&exp_};
  }

 protected:
  /// Every lookaround is zero-width at the match start. Its body is not
  /// descended into: a lookbehind body is reversed and reads the text to
  /// the left.
  StartSetResult addStartSet(StartSet &, unsigned) const override {
    return StartSetResult::Nullable;
  }

  /// Zero-width: the run is unchanged. The body is not analysed: a
  /// lookbehind may read before the search start, and a lookahead consumes
  /// nothing.
  void scanRequiredLiteral(RequiredLiteralScan &, unsigned) const override {}

 private:
  // Override emitStep() to compile our lookahead expression.
  virtual NodeList *emitStep(RegexBytecodeStream &bcs) override {
    if (endLookaround_) {
      endLookaround_();
      endLookaround_ = nullptr;
      return nullptr;
    }
    auto lookaround = bcs.emit<LookaroundInsn>();
    lookaround->invert = invert_;
    lookaround->forwards = forwards_;
    lookaround->constraints = expConstraints_;
    lookaround->mexpBegin = mexpBegin_;
    lookaround->mexpEnd = mexpEnd_;
    endLookaround_ = [lookaround, &bcs]() mutable {
      lookaround->continuation = bcs.currentOffset();
    };
    return &exp_;
  }
};

void Node::reverseNodeList(NodeList &nodes) {
  // If we have a goal node it must come at the end.
#ifndef NDEBUG
  for (const auto &node : nodes) {
    assert(
        (!node->isGoal() || (node == nodes.back())) &&
        "Goal node should only be at end");
  }
#endif

  // Reverse this list, excluding any terminating goal.
  if (!nodes.empty()) {
    bool hasGoal = nodes.back()->isGoal();
    std::reverse(nodes.begin(), nodes.end() - (hasGoal ? 1 : 0));
  }

  // Recursively reverse child nodes.
  for (auto &node : nodes) {
    node->reverseChildren();
  }
}

RequiredLiteralScan Node::scanRequiredLiteralForList(
    const NodeList &nodes,
    unsigned depth) {
  RequiredLiteralScan scan;
  if (depth >= kMaxStartSetDepth) {
    scan.endRun();
    return scan;
  }
  for (const Node *node : nodes)
    node->scanRequiredLiteral(scan, depth);
  return scan;
}

StartSetResult
Node::addStartSetForList(const NodeList &nodes, StartSet &set, unsigned depth) {
  if (depth >= kMaxStartSetDepth)
    return StartSetResult::Unknown;
  for (const Node *node : nodes) {
    StartSetResult result = node->addStartSet(set, depth);
    if (result != StartSetResult::Nullable)
      return result;
  }
  return StartSetResult::Nullable;
}

void Node::optimizeNodeList(
    NodeList &rootNodes,
    SyntaxFlags flags,
    NodeHolder &nodeHolder) {
  std::vector<NodeList *> stack;
  stack.push_back(&rootNodes);

  while (!stack.empty()) {
    auto &nodes = *stack.back();
    stack.pop_back();

    // Merge adjacent runs of char nodes.
    // For example, [CharNode('a') CharNode('b') CharNode('c')] becomes
    // [CharNode('abc')].
    for (size_t idx = 0, max = nodes.size(); idx < max; idx++) {
      auto childNodes = nodes[idx]->getChildren();
      stack.insert(stack.end(), childNodes.begin(), childNodes.end());
      // Get the range of nodes that can be successfully coalesced.
      // Only coalesce nodes that share the same icase flag.
      CodePointList chars;
      llvh::Optional<bool> runICase;
      size_t rangeStart = idx;
      while (idx < max && nodes[idx]->tryCoalesceCharacters(&chars, runICase)) {
        idx++;
      }
      if (idx - rangeStart >= 2) {
        // We successfully coalesced some nodes.
        // Replace the range with a new node.
        nodeHolder.emplace_back(new MatchCharNode(
            std::move(chars), *runICase, flags.hasEitherUnicodeFlag()));
        nodes[rangeStart] = nodeHolder.back().get();
        // Fill the remainder of the range with null (we'll clean them up after
        // the loop) and skip to the end of the range.
        // Note that rangeEnd may be one past the last valid element.
        std::fill(
            nodes.begin() + (rangeStart + 1), nodes.begin() + idx, nullptr);
      }
    }

    // Remove any nulls that we introduced.
    nodes.erase(std::remove(nodes.begin(), nodes.end(), nullptr), nodes.end());
  }
}

} // namespace regex
} // namespace hermes
#endif // HERMES_REGEX_NODE_H
