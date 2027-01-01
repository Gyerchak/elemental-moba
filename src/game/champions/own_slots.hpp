#pragma once

namespace em {
// Update already registered selectable copies in place so active unit
// pointers, draft picks and special indices remain valid across patches.
void sync_own_slots();
}
