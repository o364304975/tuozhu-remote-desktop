#ifndef FW_RELEASE_H
#define FW_RELEASE_H

// =============================================================================
//  Update feed — one place to point the firmware at its own release repo
// =============================================================================
// The device and the portal both read this header. Nothing else in the tree
// hardcodes an owner, so re-hosting the project means editing four lines here.
//
// Release contract (see README "Releasing a new version"):
//   * tag          V0.1, V0.2 ...           (leading v/V is stripped when
//                                            versions are compared)
//   * asset name   XIYUANBambu-<board>-<tag>-ota.bin
//                  <board> is BOARD_VARIANT of that build, so a device only
//                  ever sees the image compiled for its own panel.
//   * the asset is the plain app image (firmware.bin), not the merged factory
//     image: HTTPUpdate writes it straight into the inactive OTA slot.

#define FW_REPO_OWNER       "o364304975"
#define FW_REPO_NAME        "XIYUANBambu"
#define FW_ASSET_PREFIX     "XIYUANBambu"

// How often a connected device asks GitHub for the latest tag. Six hours is
// frequent enough to notice a release the same day, rare enough that the
// portal never sees a burst of TLS handshakes.
#define FW_UPDATE_INTERVAL_MS (6UL * 60UL * 60UL * 1000UL)

#endif
