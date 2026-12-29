#pragma once

#include <string>

namespace omni {

// How long to wait for ELDEN RING to publish its param tables. Long enough that
// a slow disk never loses the param pass, short enough that the worker thread
// gives up if the DLL ever lands in a process that has no params at all.
inline constexpr unsigned kParamWaitMilliseconds = 600000;

// The running executable's identity, read from its own version resource, e.g.
// "1.17.1 (eldenring.exe 2.7.1.0)". Never used as a gate -- only logged.
std::string game_build_name();

// Resolve everything OmniCaster needs from the running executable: the paramdef
// bit layout it was compiled against, and where the SoloParamRepository pointer
// lives. No build is hardcoded; a patch only breaks this if it changes both the
// accessor's code and libER's compiled address.
bool resolve_game_build();

// Block until the game has published the param tables OmniCaster edits, and
// bind them. This is also what settles which candidate address is the real
// SoloParamRepository: the tables have to carry the expected param types.
bool wait_for_params(unsigned timeout_milliseconds);

} // namespace omni
