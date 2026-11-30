#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

namespace
{
    int   asInt   (const juce::var& v, int d)   { return v.isVoid() ? d : (int) v; }
    float asFloat (const juce::var& v, float d) { return v.isVoid() ? d : (float) (double) v; }
    bool  asBool  (const juce::var& v, bool d)  { return v.isVoid() ? d : (bool) v; }
    int   shapeAsInt (const juce::var& v)
    {
        if (v.isString()) { const auto s = v.toString(); return s == "circle" ? 1 : s == "polygon" ? 2 : 0; }
        return (int) v;
    }

    Simulation::LevelBrick parseLevelBrick (const juce::var& lv)
    {
        Simulation::LevelBrick lb;
        lb.x = asFloat (lv.getProperty ("x", {}), 0.0f);
        lb.y = asFloat (lv.getProperty ("y", {}), 0.0f);
        lb.spec.id         = asInt   (lv.getProperty ("id",         {}), 0);
        lb.spec.note       = asInt   (lv.getProperty ("note",       {}), 60);
        lb.spec.velLock    = asInt   (lv.getProperty ("velLock",    {}), 0);
        lb.spec.durability = asInt   (lv.getProperty ("durability", {}), -1);
        lb.spec.shape      = shapeAsInt (lv.getProperty ("shape",   {}));
        lb.spec.shapeW     = asFloat (lv.getProperty ("shapeW",     {}), 72.0f);
        lb.spec.shapeH     = asFloat (lv.getProperty ("shapeH",     {}), 22.0f);
        lb.spec.shapeR     = asFloat (lv.getProperty ("shapeR",     {}), 20.0f);
        lb.spec.shapeSides = asInt   (lv.getProperty ("shapeSides", {}), 6);
        lb.spec.shapeSize  = asFloat (lv.getProperty ("shapeSize",  {}), 28.0f);
        lb.spec.behavior   = asInt   (lv.getProperty ("behavior",   {}), 0);
        lb.spec.target     = asInt   (lv.getProperty ("target",     {}), 0);
        return lb;
    }

    Simulation::Config parseConfig (const juce::var& v)
    {
        Simulation::Config c;

        const auto p = v.getProperty ("params", juce::var());
        auto& P = c.params;
        // clamp the load-bearing params: substeps scale with ballSpeed and note
        // volume scales with numBalls, so a malformed blob must not unbound them
        P.ballSpeed   = juce::jlimit (0.5f, 60.0f, asFloat (p.getProperty ("ballSpeed", {}), P.ballSpeed));
        P.gravity     = asFloat (p.getProperty ("gravity",     {}), P.gravity);
        P.numBalls    = juce::jlimit (0, 64, asInt (p.getProperty ("numBalls", {}), P.numBalls));
        P.spawnRate   = asFloat (p.getProperty ("spawnRate",   {}), P.spawnRate);
        P.maxBricks   = asInt   (p.getProperty ("maxBricks",   {}), P.maxBricks);
        P.noteLen     = juce::jlimit (1, 5000, asInt (p.getProperty ("noteLen", {}), P.noteLen));
        P.midiChannel = asInt   (p.getProperty ("midiChannel", {}), P.midiChannel);
        P.mode        = asInt   (p.getProperty ("mode",        {}), P.mode);
        P.speedToVel  = asBool  (p.getProperty ("speedToVel",  {}), P.speedToVel);
        P.mouseMode     = asInt   (p.getProperty ("mouseMode",     {}), P.mouseMode);
        P.forceStrength = asFloat (p.getProperty ("forceStrength", {}), P.forceStrength);
        P.forceAttract  = asBool  (p.getProperty ("forceAttract",  {}), P.forceAttract);
        P.cageRadius    = asFloat (p.getProperty ("cageRadius",    {}), P.cageRadius);
        P.paddleSize    = asFloat (p.getProperty ("paddleSize",    {}), P.paddleSize);

        if (auto* arr = v.getProperty ("slots", juce::var()).getArray())
        {
            c.slots.clear();
            for (const auto& sv : *arr)
            {
                Simulation::Slot s;
                s.id         = asInt   (sv.getProperty ("id",         {}), 0);
                s.note       = asInt   (sv.getProperty ("note",       {}), 60);
                s.prob       = asFloat (sv.getProperty ("prob",       {}), 50.0f);
                s.enabled    = asBool  (sv.getProperty ("enabled",    {}), true);
                s.velLock    = asInt   (sv.getProperty ("velLock",    {}), 0);
                s.durability = asInt   (sv.getProperty ("durability", {}), 1);
                s.shape      = asInt   (sv.getProperty ("shape",      {}), 0);
                s.shapeW     = asFloat (sv.getProperty ("shapeW",     {}), 72.0f);
                s.shapeH     = asFloat (sv.getProperty ("shapeH",     {}), 22.0f);
                s.shapeR     = asFloat (sv.getProperty ("shapeR",     {}), 20.0f);
                s.shapeSides = asInt   (sv.getProperty ("shapeSides", {}), 6);
                s.shapeSize  = asFloat (sv.getProperty ("shapeSize",  {}), 28.0f);
                c.slots.push_back (s);
            }
        }

        if (auto* earr = v.getProperty ("edges", juce::var()).getArray())
        {
            for (int i = 0; i < 4 && i < earr->size(); ++i)
            {
                const auto ev = (*earr)[i];
                c.edges[i].note     = asInt  (ev.getProperty ("note",    {}), 48);
                c.edges[i].enabled  = asBool (ev.getProperty ("enabled", {}), false);
                c.edges[i].velLock  = asInt  (ev.getProperty ("velLock", {}), 0);
                c.edges[i].behavior = asInt  (ev.getProperty ("behavior", {}), asBool (ev.getProperty ("fail", {}), false) ? 1 : 0);
                c.edges[i].target   = asInt  (ev.getProperty ("target",  {}), 0);
            }
        }

        c.brickSource  = asInt (v.getProperty ("brickSource",  {}), 0);
        c.levelVersion = asInt (v.getProperty ("levelVersion", {}), 0);
        c.activeLevel  = asInt (v.getProperty ("activeLevel",  {}), 0);
        if (auto* larr = v.getProperty ("levels", juce::var()).getArray())
        {
            c.levels.clear();
            for (const auto& L : *larr)
            {
                Simulation::LevelData ld;
                if (auto* barr = L.getProperty ("bricks", juce::var()).getArray())
                    for (const auto& lv : *barr) ld.bricks.push_back (parseLevelBrick (lv));
                ld.spawnX     = asFloat (L.getProperty ("spawnX",     {}), 0.0f);
                ld.spawnY     = asFloat (L.getProperty ("spawnY",     {}), 0.0f);
                ld.spawnAngle = asFloat (L.getProperty ("spawnAngle", {}), 0.0f);
                ld.hasSpawn   = asBool  (L.getProperty ("hasSpawn",   {}), false);
                c.levels.push_back (std::move (ld));
            }
        }
        if (c.activeLevel >= 0 && c.activeLevel < (int) c.levels.size())
        {
            const auto& A = c.levels[(size_t) c.activeLevel];
            c.level = A.bricks;
            c.spawnX = A.spawnX; c.spawnY = A.spawnY; c.spawnAngle = A.spawnAngle; c.hasSpawn = A.hasSpawn;
        }

        c.width  = asFloat (v.getProperty ("width",  {}), 1000.0f);
        c.height = asFloat (v.getProperty ("height", {}), 600.0f);
        return c;
    }
}

//==============================================================================
BreakoutMidiProcessor::BreakoutMidiProcessor()
    : juce::AudioProcessor (BusesProperties()
          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)) // silent; for host compatibility
{
    // Generous reserves + hard caps at the use sites: the audio thread must
    // never allocate, so overflow degrades gracefully instead of growing.
    blockNotes.reserve (2048);
    noteOffsets.reserve (2048);
    activeNotes.reserve (4096);
    pendingNotes.reserve (1024);
    published.balls.reserve (64);
    published.bricks.reserve (512);
}

bool BreakoutMidiProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo()
        || out == juce::AudioChannelSet::mono();
}

//==============================================================================
void BreakoutMidiProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr > 0 ? sr : 44100.0;
    stepAccumulator = 0.0;
    activeNotes.clear();
    pendingNotes.clear(); // stale deferrals were timed at the old rate/context
}

void BreakoutMidiProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                          juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int numSamples = buffer.getNumSamples();

    // ---- Host MIDI in -> UI (held notes) ----
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn())       pushMidiIn ({ m.getNoteNumber(), m.getVelocity(), true });
        else if (m.isNoteOff()) pushMidiIn ({ m.getNoteNumber(), 0, false });
    }

    // ---- Apply staged UI commands ----
    {
        const juce::SpinLock::ScopedTryLockType sl (configLock);
        if (sl.isLocked() && configDirty) { sim.applyConfig (pendingConfig); configDirty = false; }
    }
    if (resetRequested.exchange (false)) sim.reset();
    const int play = pendingPlay.exchange (-1);
    if      (play == 0) sim.setPlaying (false);
    else if (play == 1) sim.setPlaying (true);

    // ---- Host tempo / musical position (tempo-sync + quantise) ----
    double bpm = 120.0, ppqAtBlock = 0.0;
    bool havePpq = false, hostPlaying = false;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm())         bpm = *b;
            if (auto p = pos->getPpqPosition()) { ppqAtBlock = *p; havePpq = true; }
            hostPlaying = pos->getIsPlaying();
        }
    }
    if (! (bpm > 1.0)) bpm = 120.0; // standalone / hosts that report nothing
    lastBpm.store ((float) bpm);

    // ---- Feed cursor + advance simulation at a fixed 60 Hz step ----
    // Tempo-sync scales sim-time by bpm/120: the whole simulation speeds up or
    // slows down with the host so a pattern keeps its rate relative to the beat.
    // The 1/60 s timestep itself never changes (physics stays stable) — only
    // how much sim-time each audio block is worth.
    sim.setMouse (mouseX.load(), mouseY.load(), mouseActive.load());
    blockNotes.clear();
    noteOffsets.clear();
    constexpr double fixed = 1.0 / 60.0;
    const double ratio = tempoSyncOn.load() ? juce::jlimit (0.25, 3.0, bpm / 120.0) : 1.0;
    const double scaledPerSample = ratio / sampleRate;   // sim-seconds per audio sample
    const double accBefore = stepAccumulator;
    stepAccumulator += numSamples * scaledPerSample;
    int steps = 0;
    while (stepAccumulator >= fixed && steps < 12)
    {
        const auto notesBefore = blockNotes.size();
        sim.step (fixed, blockNotes);
        stepAccumulator -= fixed;
        ++steps;
        // sample position (within this block) where this step's sim-time ends —
        // notes get real offsets instead of all landing at sample 0
        const double consumed = steps * fixed - accBefore;
        const int off = juce::jlimit (0, numSamples - 1, (int) std::lround (consumed / scaledPerSample));
        for (auto i = notesBefore; i < blockNotes.size(); ++i) noteOffsets.push_back (off);
    }
    if (steps == 12 && stepAccumulator >= fixed) stepAccumulator = 0.0; // cap hit with backlog: drop it, don't spiral

    // ---- Emit generated MIDI (we are a MIDI source; drop incoming) ----
    midi.clear();
    auto emitNoteOn = [&] (const Simulation::NoteEvent& e, int atSample)
    {
        midi.addEvent (juce::MidiMessage::noteOn (e.channel, e.note, (juce::uint8) e.velocity), atSample);
        const int durSamples = juce::jmax (1, (int) std::lround (e.durationMs * sampleRate / 1000.0));
        if (activeNotes.size() < 4096)
            activeNotes.push_back ({ e.channel, e.note, atSample + durSamples });
        else // tracker full (pathological density): release immediately rather than allocate or leak a stuck note
            midi.addEvent (juce::MidiMessage::noteOff (e.channel, e.note), juce::jmin (numSamples - 1, atSample + 1));
    };

    // Quantise: blend each note-on toward the NEXT grid line by quantAmt
    // (0 = raw physics timing, 1 = hard on-grid). Real-time means notes can
    // only be delayed, never pulled earlier — bounded by one division. Only
    // meaningful with a rolling host transport that reports ppq.
    static constexpr double divPpq[] = { 0.0, 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
    const int    qi      = juce::jlimit (0, 6, quantDivIdx.load());
    const double grid    = divPpq[qi];
    const double qAmtNow = (double) quantAmt.load();
    const bool   doQuant = grid > 0.0 && qAmtNow > 0.001 && havePpq && hostPlaying;
    const double ppqPerSample = bpm / 60.0 / sampleRate;

    // Transport stopped: deferred notes would fire as ghosts — drop them.
    if (! hostPlaying && ! pendingNotes.empty()) pendingNotes.clear();

    // Drain BEFORE quantising: only notes deferred by *previous* blocks may
    // fire here. New deferrals below are relative to the next block's start —
    // draining them in the same block would emit them one block early.
    for (int i = (int) pendingNotes.size() - 1; i >= 0; --i)
    {
        auto& p = pendingNotes[(size_t) i];
        if (p.samplesUntil < numSamples)
        {
            emitNoteOn (p.event, juce::jmax (0, p.samplesUntil));
            pendingNotes.erase (pendingNotes.begin() + i);
        }
        else p.samplesUntil -= numSamples;
    }

    for (size_t i = 0; i < blockNotes.size(); ++i)
    {
        const auto& e  = blockNotes[i];
        const int   off = noteOffsets[i];
        if (! doQuant) { emitNoteOn (e, off); continue; }

        const double evPpq = ppqAtBlock + off * ppqPerSample;
        double nextGrid    = std::ceil (evPpq / grid - 1.0e-6) * grid;
        if (nextGrid < evPpq - grid * 1.0e-6) nextGrid += grid; // same tolerance as the ceil: on-grid stays on-grid
        const double tgtPpq   = evPpq + qAmtNow * (nextGrid - evPpq);
        const int    tgtSample = juce::jmax (off, (int) std::lround ((tgtPpq - ppqAtBlock) / ppqPerSample));
        if      (tgtSample < numSamples)         emitNoteOn (e, tgtSample);
        else if (pendingNotes.size() < 1024)     pendingNotes.push_back ({ e, tgtSample - numSamples });
        else                                     emitNoteOn (e, off); // queue full: emit unquantised, never allocate
    }
    for (int i = (int) activeNotes.size() - 1; i >= 0; --i)
    {
        auto& a = activeNotes[(size_t) i];
        if (a.samplesRemaining < numSamples)
        {
            midi.addEvent (juce::MidiMessage::noteOff (a.channel, a.note),
                           juce::jlimit (0, juce::jmax (0, numSamples - 1), a.samplesRemaining));
            activeNotes.erase (activeNotes.begin() + i);
        }
        else
        {
            a.samplesRemaining -= numSamples;
        }
    }

    // ---- Publish render snapshot for the editor ----
    {
        const juce::SpinLock::ScopedTryLockType sl (snapLock);
        if (sl.isLocked()) sim.writeSnapshot (published);
    }
}

//==============================================================================
void BreakoutMidiProcessor::setConfig (const Simulation::Config& cfg)
{
    const juce::SpinLock::ScopedLockType sl (configLock);
    pendingConfig = cfg;
    configDirty = true;
}

void BreakoutMidiProcessor::setPlaying (bool shouldPlay) { pendingPlay.store (shouldPlay ? 1 : 0); }
void BreakoutMidiProcessor::requestReset()               { resetRequested.store (true); }

void BreakoutMidiProcessor::setMouse (float x, float y, bool active)
{
    mouseX.store (x); mouseY.store (y); mouseActive.store (active);
}

void BreakoutMidiProcessor::applySyncParams (const juce::var& v)
{
    const auto p = v.getProperty ("params", juce::var());
    tempoSyncOn.store ((bool) p.getProperty ("tempoSync", false));
    quantDivIdx.store ((int)  p.getProperty ("quantDiv", 0));
    quantAmt.store (juce::jlimit (0.0f, 1.0f, (float) ((double) p.getProperty ("quantAmt", 100.0) / 100.0)));
}

void BreakoutMidiProcessor::setStateFromVar (const juce::var& v)
{
    { const juce::ScopedLock sl (stateLock); stateJson = juce::JSON::toString (v); }
    setConfig (parseConfig (v));
    applySyncParams (v);
    if (v.hasProperty ("playing")) setPlaying ((bool) v.getProperty ("playing", false));
}

juce::var BreakoutMidiProcessor::getStateVar()
{
    juce::String json;
    { const juce::ScopedLock sl (stateLock); json = stateJson; }
    return json.isEmpty() ? juce::var() : juce::JSON::parse (json);
}

juce::var BreakoutMidiProcessor::getRestoreVar()
{
    juce::String json;
    { const juce::ScopedLock sl (stateLock); json = restoreJson; }
    return json.isEmpty() ? juce::var() : juce::JSON::parse (json);
}

void BreakoutMidiProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::String json;
    { const juce::ScopedLock sl (stateLock); json = stateJson; }
    juce::MemoryOutputStream (dest, false).writeText (json, false, false, nullptr);
}

void BreakoutMidiProcessor::setStateInformation (const void* data, int size)
{
    const juce::String json = juce::String::createStringFromData (data, size);
    if (json.isEmpty()) return;
    const auto v = juce::JSON::parse (json);
    { const juce::ScopedLock sl (stateLock); stateJson = json; restoreJson = json; }
    stateEpoch.fetch_add (1);
    setConfig (parseConfig (v));
    applySyncParams (v);
    if (v.hasProperty ("playing")) setPlaying ((bool) v.getProperty ("playing", false));
}

Simulation::RenderState BreakoutMidiProcessor::getRenderSnapshot()
{
    const juce::SpinLock::ScopedLockType sl (snapLock);
    return published; // copy on the message thread
}

//==============================================================================
void BreakoutMidiProcessor::pushMidiIn (const MidiInEvent& e)
{
    const auto scope = midiInFifo.write (1);
    if (scope.blockSize1 > 0)      midiInBuffer[scope.startIndex1] = e;
    else if (scope.blockSize2 > 0) midiInBuffer[scope.startIndex2] = e;
}

bool BreakoutMidiProcessor::popMidiIn (MidiInEvent& out)
{
    const auto scope = midiInFifo.read (1);
    if (scope.blockSize1 > 0) { out = midiInBuffer[scope.startIndex1]; return true; }
    if (scope.blockSize2 > 0) { out = midiInBuffer[scope.startIndex2]; return true; }
    return false;
}

//==============================================================================
juce::AudioProcessorEditor* BreakoutMidiProcessor::createEditor()
{
    return new BreakoutMidiEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BreakoutMidiProcessor();
}
