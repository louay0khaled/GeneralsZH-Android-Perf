//=============================================================================
// BaseFunctions.h
//
// Copyright 2025 TheSuperHackers. See LICENSE.md for details.
//
// Utility free functions shared by the Lib headers.
//=============================================================================
#pragma once

//-------------------------------------------------------------------------------------------------
// Casts a value to a narrower or different type and asserts that the value survives the cast.
//
template <typename T, typename U>
inline T check_cast(U value)
{
	const T result = static_cast<T>(value);
	DEBUG_ASSERTCRASH(static_cast<U>(result) == value && (result < T()) == (value < U()), ("check_cast changed the value"));
	return result;
}
