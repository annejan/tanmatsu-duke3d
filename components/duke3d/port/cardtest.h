// SPDX-FileCopyrightText: 2027 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Does the SD card work with the internal RAM full? For the step "cardtest" of
// a script on the card; not in a release build.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/// Fills the internal RAM for a moment, writes and reads a small file in
/// `folder` three times and logs "CARDTEST: PASS", "FAIL" or "SHOWS NOTHING".
void cardtest_run(const char* folder);

#ifdef __cplusplus
}
#endif
