#include "SnapshotBudget.hpp"
#include "p4_camera_route.h"
#include <cassert>

int main() {
  using namespace bambu_camera;
  assert(snapshotPreferredBudget(45000, true) == 30000);
  assert(snapshotRemainingBudget(45000, 30000) == 15000);
  assert(snapshotRemainingBudget(45000, 5000) == 40000);
  assert(snapshotRemainingBudget(45000, 45000) == 0);
  assert(snapshotRemainingBudget(45000, 50000) == 0);
  assert(snapshotPreferredBudget(45000, false) == 45000);
  assert(snapshotPreferredBudget(1, true) == 1);
  assert(snapshotRemainingBudget(0, 0) == 0);

  P4CameraRoutePreference route;
  assert(route.preferRelay());
  route.observe(true, 2); assert(!route.preferRelay());
  route.observe(false, 3); assert(!route.preferRelay());
  route.observe(true, 0); assert(!route.preferRelay());
  route.observe(true, 3); assert(route.preferRelay());
  route.observe(true, 1); assert(!route.preferRelay());
}
