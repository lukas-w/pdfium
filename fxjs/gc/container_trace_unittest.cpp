// Copyright 2020 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "fxjs/gc/container_trace.h"

#include <stdint.h>

#include <list>
#include <map>
#include <set>
#include <vector>

#include "fxjs/gc/containers.h"
#include "testing/fxgc_unittest.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"

namespace {

class Thing : public cppgc::GarbageCollected<Thing> {
 public:
  void Trace(cppgc::Visitor* visitor) const {}
};

class CountingVisitor {
 public:
  CountingVisitor() = default;

  void Trace(const void* that) { ++call_count_; }
  int call_count() const { return call_count_; }

 private:
  int call_count_ = 0;
};

class ContainerTraceTest : public FXGCUnitTest {};

}  // namespace

TEST_F(ContainerTraceTest, ActualListTrace) {
  std::list<cppgc::Member<Thing>> thing;
  thing.emplace_back(nullptr);

  CountingVisitor cv;
  ContainerTrace(&cv, thing);
  EXPECT_EQ(1, cv.call_count());
}

TEST_F(ContainerTraceTest, ActualMapTraceFirst) {
  cppgc::Persistent<GCedMap<Thing, int>> thing =
      cppgc::MakeGarbageCollected<GCedMap<Thing, int>>(
          heap()->GetAllocationHandle());

  thing->storage[nullptr] = 42;

  CountingVisitor cv;
  ContainerTrace(&cv, thing->storage);
  EXPECT_EQ(1, cv.call_count());
}

TEST_F(ContainerTraceTest, ActualMapTraceSecond) {
  cppgc::Persistent<GCedMap<int, Thing>> thing =
      cppgc::MakeGarbageCollected<GCedMap<int, Thing>>(
          heap()->GetAllocationHandle());

  thing->storage[42] = nullptr;

  CountingVisitor cv;
  ContainerTrace(&cv, thing->storage);
  EXPECT_EQ(1, cv.call_count());
}

TEST_F(ContainerTraceTest, ActualMapTraceBoth) {
  cppgc::Persistent<GCedMap<Thing, Thing>> thing =
      cppgc::MakeGarbageCollected<GCedMap<Thing, Thing>>(
          heap()->GetAllocationHandle());

  thing->storage[nullptr] = nullptr;

  CountingVisitor cv;
  ContainerTrace(&cv, thing->storage);
  EXPECT_EQ(2, cv.call_count());
}

TEST_F(ContainerTraceTest, ActualSetTrace) {
  cppgc::Persistent<GCedSet<Thing>> thing =
      cppgc::MakeGarbageCollected<GCedSet<Thing>>(
          heap()->GetAllocationHandle());

  thing->storage.insert(nullptr);

  CountingVisitor cv;
  ContainerTrace(&cv, thing->storage);
  EXPECT_EQ(1, cv.call_count());
}

TEST_F(ContainerTraceTest, ActualVectorTrace) {
  cppgc::Persistent<GCedVector<Thing>> thing =
      cppgc::MakeGarbageCollected<GCedVector<Thing>>(
          heap()->GetAllocationHandle());

  thing->storage.emplace_back(nullptr);

  CountingVisitor cv;
  ContainerTrace(&cv, thing->storage);
  EXPECT_EQ(1, cv.call_count());
}
