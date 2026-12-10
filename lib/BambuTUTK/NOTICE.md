# BambuTUTK experimental transport

Adapted from ClusterM/open-bamboo-networking (AGPL-3.0), commit 2c17a64b5075dc98af977b098d12dd3c39a9c670.
Source: https://github.com/ClusterM/open-bamboo-networking

The TUTK transport and FEC implementation retain upstream licensing.
This module adds an ESP32-P4 mbedTLS backend, bounded snapshot transfers,
and PSRAM allocation. Firmware linking this module must satisfy AGPL-3.0;
the rest of the repository retains its existing notices and licenses.

The Arduino 4 P4 build links Mbed TLS 3.6.8 for this client's cryptography.
The source is pinned to upstream commit `82e69999f91126589a28b70dd75b69fbcabe2711`.
[Upstream source](https://github.com/Mbed-TLS/mbedtls/tree/82e69999f91126589a28b70dd75b69fbcabe2711) · [Mbed TLS license](../../docs/licenses/Mbed-TLS-3.6.8.txt)

No application private key, account token, or device credential is included.
