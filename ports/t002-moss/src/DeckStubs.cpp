// The reader's plugins are not part of the deck, but shared code asks about them.

#include "util/PluginEvents.h"
#include "util/PluginLocations.h"

void pluginevents::drain(GfxRenderer*, size_t, DrainLimits) {}
bool PluginLocations::anyPluginInstalledOnDisk() { return false; }
