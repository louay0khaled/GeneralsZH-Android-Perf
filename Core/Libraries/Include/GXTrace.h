/*
**	GeneralsX @build Android port 30/07/2026
**
**	Opt-in diagnostic tracing.
**
**	The [GX-TRACE] instrumentation in the font/text/GUI paths is invaluable
**	when chasing a hang, but several of its sites sit inside per-frame code
**	(Render2DSentenceClass::Render alone emits 4-12 lines every frame, each
**	followed by an fflush). Left permanently on, it produced tester logs
**	that were 100% trace spam: the engine log grows unbounded on disk, and
**	the in-app log export keeps only a bounded slice, so session startup --
**	device/GPU/driver banner, INI loading, DXVK init, i.e. the part that
**	actually explains a failure -- was always scrolled away by the time a
**	report was filed. A real case: issue #2's 2026-07-26 log from a Galaxy
**	S24+ contained 2,681 lines, every one of them trace output, and not a
**	single line about what went wrong.
**
**	So tracing is now off unless explicitly requested. Two ways to turn it
**	on, checked once on first use:
**
**	  - GX_TRACE environment variable, set to anything but empty or "0"
**	    (for developers: adb shell setprop / a wrapper script).
**	  - a file named "gx_trace.txt" in the game data folder (the process
**	    working directory by the time anything traces). This is the one to
**	    tell a tester about: no adb, no rebuild, they already manage that
**	    folder. Delete the file to turn tracing back off.
**
**	When disabled the macro costs one already-resolved bool load, so it is
**	safe to leave in per-frame paths.
**
**	GeneralsX @feature Android port 31/07/2026 GX_PERF is a second, separate
**	opt-in for just the low-volume [GX-PERF] per-subsystem frame-timing
**	summary (one line per second, see GameEngine::update()) -- deliberately
**	independent of GX_TRACE/gx_trace.txt. A real multi-minute session with
**	gx_trace.txt on produced a >70 MB stderr log; the in-app log viewer's
**	head+tail export (LogViewerActivity, 200 KB cap) then elided the entire
**	middle of the session -- exactly where sustained gameplay, and every
**	[GX-PERF] sample from it, lived. A tester who only needs the frame-time
**	breakdown, not full font/UI tracing, can now get it without drowning the
**	exported log: a "gx_perf.txt" marker file or GX_PERF env var enables
**	[GX-PERF] on its own, at native cost even over a long session. Enabling
**	GX_TRACE also implies this (a full trace session naturally wants the
**	perf summary too).
*/

#pragma once

#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace GXTrace
{

	inline bool computeEnabled()
	{
		const char *env = getenv("GX_TRACE");
		if (env != nullptr && env[0] != '\0' && env[0] != '0') {
			return true;
		}

		// Relative on purpose: the engine chdir()s into the selected game
		// data folder during startup, long before any traced code runs.
		FILE *marker = fopen("gx_trace.txt", "r");
		if (marker != nullptr) {
			fclose(marker);
			return true;
		}

		return false;
	}

	inline bool isEnabled()
	{
		// Function-local static: resolved once, thread-safe since C++11, and
		// shared across every translation unit that includes this header.
		static const bool enabled = computeEnabled();
		return enabled;
	}

	inline bool computePerfEnabled()
	{
		const char *env = getenv("GX_PERF");
		if (env != nullptr && env[0] != '\0' && env[0] != '0') {
			return true;
		}

		FILE *marker = fopen("gx_perf.txt", "r");
		if (marker != nullptr) {
			fclose(marker);
			return true;
		}

		return false;
	}

	inline bool isPerfEnabled()
	{
		// GX_TRACE implies GX_PERF: a full trace session wants the summary too.
		static const bool enabled = isEnabled() || computePerfEnabled();
		return enabled;
	}

	// GeneralsZH-Android-Perf v0.1: the frame governor (dynamic-LOD
	// thresholds tuned for a 90 fps target plus the GLES render-scale
	// steps) is ON by default; this is its kill switch, same marker-file
	// pattern as the opt-ins above but inverted. GX_NOGOVERNOR set to
	// anything but empty/"0", or a "gx_nogovernor.txt" file in the game
	// data folder, turns the governor off for an A/B run.
	inline bool computeGovernorDisabled()
	{
		const char *env = getenv("GX_NOGOVERNOR");
		if (env != nullptr && env[0] != '\0' && env[0] != '0') {
			return true;
		}

		FILE *marker = fopen("gx_nogovernor.txt", "r");
		if (marker != nullptr) {
			fclose(marker);
			return true;
		}

		return false;
	}

	inline bool isGovernorEnabled()
	{
		static const bool enabled = !computeGovernorDisabled();
		return enabled;
	}

	// GeneralsZH-Android-Perf v0.2: kill switch for the fixed-timestep
	// accumulator (Step 1 of the sim/render decoupling, GameEngine.cpp).
	// The accumulator is ON by default: it banks up to two logic ticks per
	// rendered frame so a slow frame runs a second tick instead of dropping
	// the game time. GX_NOACCUM set to anything but empty/"0", or a
	// "gx_noaccum.txt" file in the game data folder, restores the old
	// one-tick-per-frame bank.
	inline bool computeAccumDisabled()
	{
		const char *env = getenv("GX_NOACCUM");
		if (env != nullptr && env[0] != '\0' && env[0] != '0') {
			return true;
		}

		FILE *marker = fopen("gx_noaccum.txt", "r");
		if (marker != nullptr) {
			fclose(marker);
			return true;
		}

		return false;
	}

	inline bool isAccumEnabled()
	{
		static const bool enabled = !computeAccumDisabled();
		return enabled;
	}

	// GeneralsZH-Android-Perf v0.2.1: kill switch for the particle texture
	// atlas (W3DParticleSys). The atlas is ON by default; GX_NOATLAS set to
	// anything but empty/"0", or a "gx_noatlas.txt" file in the game data
	// folder, disables it so particles render from their source textures
	// (the pre-atlas path) for an A/B run.
	inline bool computeAtlasDisabled()
	{
		const char *env = getenv("GX_NOATLAS");
		if (env != nullptr && env[0] != '\0' && env[0] != '0') {
			return true;
		}

		FILE *marker = fopen("gx_noatlas.txt", "r");
		if (marker != nullptr) {
			fclose(marker);
			return true;
		}

		return false;
	}

	inline bool isAtlasEnabled()
	{
		static const bool enabled = !computeAtlasDisabled();
		return enabled;
	}

	// GeneralsX @performance Muse 09/12/2026 v0.5 flow-field kill switch:
	// GX_NOFLOWFIELD set to anything but empty/"0", or a "gx_noflowfield.txt" file
	// in the game data folder, disables flow-field routing so every queued
	// request runs its own A* search (v0.3 behaviour) for an A/B run.
	inline bool computeFlowFieldDisabled()
	{
		const char *env = getenv("GX_NOFLOWFIELD");
		if (env != nullptr && env[0] != '\0' && env[0] != '0') {
			return true;
		}

		FILE *marker = fopen("gx_noflowfield.txt", "r");
		if (marker != nullptr) {
			fclose(marker);
			return true;
		}

		return false;
	}

	inline bool isFlowFieldEnabled()
	{
		static const bool enabled = !computeFlowFieldDisabled();
		return enabled;
	}

	// GeneralsX @performance Muse 09/12/2026 v0.5 repath-suppression kill switch:
	// GX_NOSUPPRESS set to anything but empty/"0", or a "gx_nosuppress.txt" file
	// in the game data folder, disables the repath gates (target-moved and
	// transient-blocking suppression) for an A/B run.
	inline bool computeSuppressDisabled()
	{
		const char *env = getenv("GX_NOSUPPRESS");
		if (env != nullptr && env[0] != '\0' && env[0] != '0') {
			return true;
		}

		FILE *marker = fopen("gx_nosuppress.txt", "r");
		if (marker != nullptr) {
			fclose(marker);
			return true;
		}

		return false;
	}

	inline bool isSuppressEnabled()
	{
		static const bool enabled = !computeSuppressDisabled();
		return enabled;
	}

	// GeneralsX @feature Android port 09/09/2026 A third, separate opt-in, for the
	// [GX-AUDIO] instrumentation. Chasing the silent intro movies and the fragmenting
	// loading music took several device sessions, and every one of them needed a log
	// with the audio path talking -- queue depth, source state, what the movie decoder
	// handed over. That instrumentation is worth keeping: audio faults are invisible in
	// a normal log and impossible to reason about without it. But it is per-audio-frame
	// output, so leaving it permanently on buries the rest of the log.
	//
	// Deliberately NOT implied by GX_TRACE: a font/GUI trace session already produces
	// enormous logs, and someone chasing a hang does not want the audio path in there
	// too. The launcher's Diagnostics section creates the marker file, so a tester who
	// is asked for an audio log just flips a switch.
	inline bool computeAudioEnabled()
	{
		const char *env = getenv("GX_AUDIO_TRACE");
		if (env != nullptr && env[0] != '\0' && env[0] != '0') {
			return true;
		}

		FILE *marker = fopen("gx_audio_trace.txt", "r");
		if (marker != nullptr) {
			fclose(marker);
			return true;
		}

		return false;
	}

	inline bool isAudioEnabled()
	{
		static const bool enabled = computeAudioEnabled();
		return enabled;
	}

	// GeneralsX @feature Android port 13/09/2026 [GX-NET] -- every HTTP request the
	// GeneralsOnline client makes, with the status and body it got back.
	//
	// The engine already logs these through NetworkLog, but not usefully for this:
	// that log lives in the game's own GeneralsOnlineData folder (which the in-app
	// log export does not collect), and its release-build redaction replaces the
	// WHOLE response body with "<redacted>" whenever the word "token" appears
	// anywhere in it -- which is every auth response, i.e. exactly the ones worth
	// reading. This writes to stderr instead, so it lands in generals-stderr.log
	// alongside everything else a tester already knows how to send, and it redacts
	// the token VALUE rather than the response that contained it.
	//
	// Sign-in itself happens in the launcher, which keeps its own log of the same
	// shape (NetworkTrace.java); this is the other half, for everything that goes
	// wrong after the game starts -- lobbies, matchmaking, the session refresh.
	inline bool computeNetEnabled()
	{
		const char *env = getenv("GX_NET_TRACE");
		if (env != nullptr && env[0] != '\0' && env[0] != '0') {
			return true;
		}

		FILE *marker = fopen("gx_net_trace.txt", "r");
		if (marker != nullptr) {
			fclose(marker);
			return true;
		}

		return false;
	}

	// GeneralsX @performance Android port 25/10/2026 The trace the launcher's Replay check turns
	// on is for the replay it checks. The engine reads the marker once per process, so a player who
	// went on from the checked replay to a skirmish in the same run had every frame traced -- the
	// checksum parts, the libm call counts -- and an 8-player skirmish fell to 2-5 fps. The launcher
	// says when the marker is the check's (-gxCheckTrace); GameLogic::startNewGame then suspends
	// the trace for any game that is not a replay playback.
	inline bool &netCheckOwnedSlot()
	{
		static bool owned = false;
		return owned;
	}

	inline bool &netSuspendedSlot()
	{
		static bool suspended = false;
		return suspended;
	}

	inline void setNetCheckOwned(bool owned) { netCheckOwnedSlot() = owned; }
	inline bool netCheckOwned() { return netCheckOwnedSlot(); }
	inline void setNetSuspended(bool suspended) { netSuspendedSlot() = suspended; }

	inline bool isNetEnabled()
	{
		static const bool enabled = computeNetEnabled();
		return enabled && !netSuspendedSlot();
	}

	// GeneralsX @feature Android port 22/09/2026 Who is running right now.
	//
	// An object appearing out of nowhere on frame 0 is only diagnosable if the
	// log says what put it there. The map objects, the multiplayer starting
	// units and the map's own scripts all reach GameLogic::registerObject
	// through the same door, and by the time it is reached the call stack no
	// longer says which one. ScriptEngine parks the running script's name here
	// for the duration of its execution and clears it afterwards, so a creation
	// or a destruction can name the script responsible, or say "engine" when no
	// script was running. Trace-only, single-threaded logic thread, and the
	// pointer is owned by the script that is still alive for the call's extent.
	inline const char *&currentScriptSlot()
	{
		static const char *name = nullptr;
		return name;
	}

	inline void setCurrentScript( const char *name ) { currentScriptSlot() = name; }

	inline const char *currentScript()
	{
		const char *name = currentScriptSlot();
		return (name != nullptr && name[0] != '\0') ? name : "engine";
	}

	// GeneralsX @performance Android port 08/12/2026 Logic sub-bucket timing.
	// The [GX-PERF] "logic=" bucket says a tick was slow, never which part of
	// the tick. Device logs showed single logic ticks of 1-3.4 s with render
	// at ~11 ms, so the next log has to name the subsystem that owns such a
	// tick. GameLogic::update() brackets its phases with the timers below:
	// script (ScriptEngine), ai (TheAI player/team updates), objects (the
	// update-module loops), and path (time inside Pathfinder A* entry
	// points, wherever they are called from -- the pathfind queue inside
	// AI::update or a synchronous findPath from an AIUpdate module). Phase
	// timers report net of the path time accrued inside them, and "other"
	// is the tick remainder (terrain logic, CRC, commands, recorder,
	// destroy list, stores), so the five buckets always sum to the tick.
	// Per one-second window (flushed by GameEngine next to [GX-PERF]) the
	// window keeps per-tick averages, per-bucket single-tick maxima, and
	// the worst tick's own split. Gated on isPerfEnabled() like the rest
	// of [GX-PERF]: when off, no clock is read and behavior is unchanged.
	// Timing reads only -- no ordering, RNG or gameplay effect.
	enum LogicBucket
	{
		LOGIC_BUCKET_SCRIPT = 0,
		LOGIC_BUCKET_AI,
		LOGIC_BUCKET_PATH,
		LOGIC_BUCKET_OBJECTS,
		LOGIC_BUCKET_OTHER,
		LOGIC_BUCKET_COUNT
	};

	struct LogicWindow
	{
		double sumUs[LOGIC_BUCKET_COUNT] = {};
		double maxUs[LOGIC_BUCKET_COUNT] = {};
		double worstTickUs = 0.0;
		double worstUs[LOGIC_BUCKET_COUNT] = {};
		int ticks = 0;
	};

	struct LogicStaging
	{
		bool active = false;
		std::chrono::steady_clock::time_point tickStart;
		double bucketUs[LOGIC_BUCKET_COUNT] = {};
		double pathUs = 0.0;
		int pathDepth = 0;
		std::chrono::steady_clock::time_point pathStart;
	};

	inline LogicWindow &logicWindow()
	{
		static LogicWindow window;
		return window;
	}

	inline LogicStaging &logicStaging()
	{
		static LogicStaging staging;
		return staging;
	}

	inline void logicWindowClear()
	{
		logicWindow() = LogicWindow();
	}

	// GeneralsX @performance Muse 08/12/2026 Pathfinding budget proof counters:
	// searches started/completed/suspended, cells expanded, and zone-rebuild slice
	// time per emission window, so a device log proves the per-tick bound holds
	// (suspensions happening, no unbounded search). Timing/counts only, gated on
	// isPerfEnabled() at the increment sites, nothing the simulation reads.
	struct PathStats
	{
		long started = 0;
		long completed = 0;
		long suspended = 0;
		long cells = 0;
		double zoneUs = 0.0;
		double zoneMaxUs = 0.0;
		long zoneSwaps = 0;
		// GeneralsX @performance Muse 09/12/2026 v0.5 work-reduction proof:
		// flow fields built and sampled (one field serves a whole group),
		// clusters expanded building them, repaths the suppression gates
		// held back, and partial paths that scheduled a continuation search
		// instead of losing the way.
		long flowFields = 0;
		long fieldHits = 0;
		long clustersExpanded = 0;
		long repathsSuppressed = 0;
		long partialContinuations = 0;
	};

	inline PathStats &pathStats()
	{
		static PathStats stats;
		return stats;
	}

	inline void pathStatsClear()
	{
		pathStats() = PathStats();
	}

	inline void logicTickBegin()
	{
		if (!isPerfEnabled())
			return;
		LogicStaging &s = logicStaging();
		s = LogicStaging();
		s.active = true;
		s.tickStart = std::chrono::steady_clock::now();
	}

	inline void logicTickEnd()
	{
		LogicStaging &s = logicStaging();
		if (!s.active)
			return;
		s.active = false;

		const double totalUs = std::chrono::duration<double, std::micro>(
			std::chrono::steady_clock::now() - s.tickStart).count();
		double splitUs[LOGIC_BUCKET_COUNT];
		splitUs[LOGIC_BUCKET_SCRIPT] = s.bucketUs[LOGIC_BUCKET_SCRIPT];
		splitUs[LOGIC_BUCKET_AI] = s.bucketUs[LOGIC_BUCKET_AI];
		splitUs[LOGIC_BUCKET_PATH] = s.pathUs;
		splitUs[LOGIC_BUCKET_OBJECTS] = s.bucketUs[LOGIC_BUCKET_OBJECTS];
		double otherUs = totalUs - (splitUs[LOGIC_BUCKET_SCRIPT] + splitUs[LOGIC_BUCKET_AI]
			+ splitUs[LOGIC_BUCKET_PATH] + splitUs[LOGIC_BUCKET_OBJECTS]);
		if (otherUs < 0.0)
			otherUs = 0.0;
		splitUs[LOGIC_BUCKET_OTHER] = otherUs;

		LogicWindow &w = logicWindow();
		for (int i = 0; i < LOGIC_BUCKET_COUNT; ++i)
		{
			w.sumUs[i] += splitUs[i];
			if (splitUs[i] > w.maxUs[i])
				w.maxUs[i] = splitUs[i];
		}
		if (totalUs > w.worstTickUs)
		{
			w.worstTickUs = totalUs;
			for (int i = 0; i < LOGIC_BUCKET_COUNT; ++i)
				w.worstUs[i] = splitUs[i];
		}
		++w.ticks;
	}

	inline void logicRecordPhase(int bucket, double netUs)
	{
		LogicStaging &s = logicStaging();
		if (s.active && bucket >= 0 && bucket < LOGIC_BUCKET_COUNT)
			s.bucketUs[bucket] += netUs;
	}

	// Depth-guarded so a findPath nested inside processPathfindQueue is
	// counted once, as part of the outermost path scope.
	inline void logicPathEnter()
	{
		if (!isPerfEnabled())
			return;
		LogicStaging &s = logicStaging();
		if (s.pathDepth++ == 0)
			s.pathStart = std::chrono::steady_clock::now();
	}

	inline void logicPathExit()
	{
		if (!isPerfEnabled())
			return;
		LogicStaging &s = logicStaging();
		if (--s.pathDepth == 0 && s.active)
		{
			s.pathUs += std::chrono::duration<double, std::micro>(
				std::chrono::steady_clock::now() - s.pathStart).count();
		}
		if (s.pathDepth < 0)
			s.pathDepth = 0;
	}

	struct LogicTickScope
	{
		LogicTickScope() { logicTickBegin(); }
		~LogicTickScope() { logicTickEnd(); }
	};

	struct LogicPathScope
	{
		LogicPathScope() { logicPathEnter(); }
		~LogicPathScope() { logicPathExit(); }
	};

	// Times one GameLogic::update() phase net of any Pathfinder time
	// accrued inside it (that time belongs to the path bucket).
	struct LogicPhaseTimer
	{
		int bucket;
		bool on;
		std::chrono::steady_clock::time_point t0;
		double path0;

		explicit LogicPhaseTimer(int phaseBucket)
			: bucket(phaseBucket), on(isPerfEnabled()), path0(0.0)
		{
			if (on)
			{
				t0 = std::chrono::steady_clock::now();
				path0 = logicStaging().pathUs;
			}
		}

		~LogicPhaseTimer()
		{
			if (!on)
				return;
			const double grossUs = std::chrono::duration<double, std::micro>(
				std::chrono::steady_clock::now() - t0).count();
			const double pathUs = logicStaging().pathUs - path0;
			logicRecordPhase(bucket, grossUs - pathUs);
		}
	};

}  // namespace GXTrace

// Usage: GX_TRACE("Some_Function: about to do the thing x=%d\n", x);
// The "[GX-TRACE] " prefix and the flush are supplied here.
#define GX_TRACE(...)                                     \
	do {                                                  \
		if (GXTrace::isEnabled()) {                        \
			fprintf(stderr, "[GX-TRACE] " __VA_ARGS__);    \
			fflush(stderr);                                \
		}                                                 \
	} while (0)

// Usage: GX_PERF_TRACE("[GX-PERF] frames=%d ...\n", n); -- caller supplies
// its own tag/prefix (unlike GX_TRACE), since callers of this one already
// have a specific line format. Gated on isPerfEnabled(), not isEnabled(),
// so it works with just gx_perf.txt/GX_PERF -- see the header comment above.
#define GX_PERF_TRACE(...)                                \
	do {                                                  \
		if (GXTrace::isPerfEnabled()) {                     \
			fprintf(stderr, __VA_ARGS__);                  \
			fflush(stderr);                                \
		}                                                 \
	} while (0)

// Usage: GX_AUDIO_TRACE("stream stopped: src=%u\n", src);
// The "[GX-AUDIO] " prefix and the flush are supplied here, as for GX_TRACE.
// Gated on isAudioEnabled() alone -- see the note on computeAudioEnabled().
#define GX_AUDIO_TRACE(...)                               \
	do {                                                  \
		if (GXTrace::isAudioEnabled()) {                     \
			fprintf(stderr, "[GX-AUDIO] " __VA_ARGS__);        \
			fflush(stderr);                                    \
		}                                                 \
	} while (0)

// Usage: GX_NET_TRACE("POST %s -> %ld\n", uri, status);
// The "[GX-NET] " prefix and the flush are supplied here, as for GX_TRACE.
#define GX_NET_TRACE(...)                                 \
	do {                                                  \
		if (GXTrace::isNetEnabled()) {                       \
			fprintf(stderr, "[GX-NET] " __VA_ARGS__);          \
			fflush(stderr);                                    \
		}                                                 \
	} while (0)
