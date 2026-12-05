#pragma once

// Not features.h: the simulator puts this folder on the <> include path, where
// that name hides the C library's own header.
//
// Every feature is on unless its define is set. Code branches on these with
// if (kSleep) rather than #ifdef, so every line compiles in every build. #if
// is only for art an off build must not carry in flash.

#ifdef CLIMB_BUDDY_SHARED_PET
constexpr bool kPetPerClimber = false;
#else
constexpr bool kPetPerClimber = true;
#endif

#ifdef CLIMB_BUDDY_NO_SLEEP
constexpr bool kSleep = false;
#else
constexpr bool kSleep = true;
#endif

#ifdef CLIMB_BUDDY_NO_NIGHT
constexpr bool kNight = false;
#else
constexpr bool kNight = true;
#endif

#ifdef CLIMB_BUDDY_NO_HEADLAMP
constexpr bool kHeadlamp = false;
#else
constexpr bool kHeadlamp = true;
#endif

#ifdef CLIMB_BUDDY_NO_CALLS
constexpr bool kCalls = false;
#else
constexpr bool kCalls = true;
#endif

#ifdef CLIMB_BUDDY_NO_GROWTH
constexpr bool kGrowth = false;
#else
constexpr bool kGrowth = true;
#endif

#ifdef CLIMB_BUDDY_NO_STATS
constexpr bool kStats = false;
#else
constexpr bool kStats = true;
#endif

#ifdef CLIMB_BUDDY_NO_ENERGY
constexpr bool kEnergy = false;
#else
constexpr bool kEnergy = true;
#endif

#ifdef CLIMB_BUDDY_NO_GAME
constexpr bool kGame = false;
#else
constexpr bool kGame = true;
#endif
