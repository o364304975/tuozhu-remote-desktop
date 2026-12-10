#pragma once

#include <cstring>
#include <ctime>

// Only these status fields are read by the dashboard. Internal capture stages,
// resource measurements and diagnostic results do not change its pixels.
struct P4CameraDisplayStatus {
  time_t nextUpdateAt = 0;
  bool busy = false;
  bool automatic = false;
  char blockedBy[24]{};

  bool operator==(const P4CameraDisplayStatus& other) const {
    return nextUpdateAt == other.nextUpdateAt && busy == other.busy &&
           automatic == other.automatic && std::strcmp(blockedBy, other.blockedBy) == 0;
  }
};
