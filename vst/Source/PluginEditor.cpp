#include "PluginEditor.h"
#include "BinaryData.h"

namespace
{
    juce::WebBrowserComponent::Options makeOptions (
        BreakoutMidiProcessor& proc,
        std::function<std::optional<juce::WebBrowserComponent::Resource> (const juce::String&)> resourceProvider)
    {
        using WBC = juce::WebBrowserComponent;
        return WBC::Options{}
            .withBackend (WBC::Options::Backend::webview2)
            .withWinWebView2Options (WBC::Options::WinWebView2{}
                                         .withUserDataFolder (juce::File::getSpecialLocation (juce::File::tempDirectory)))
            .withNativeIntegrationEnabled()
            .withResourceProvider (std::move (resourceProvider))
            .withNativeFunction ("setConfig", [&proc] (const juce::Array<juce::var>& a, WBC::NativeFunctionCompletion complete)
            {
                if (a.size() >= 1) proc.setStateFromVar (a[0]);
                complete (juce::var());
            })
            .withNativeFunction ("getState", [&proc] (const juce::Array<juce::var>&, WBC::NativeFunctionCompletion complete)
            {
                complete (proc.getStateVar());
            })
            .withNativeFunction ("setPlaying", [&proc] (const juce::Array<juce::var>& a, WBC::NativeFunctionCompletion complete)
            {
                if (a.size() >= 1) proc.setPlaying ((bool) a[0]);
                complete (juce::var());
            })
            .withNativeFunction ("resetSim", [&proc] (const juce::Array<juce::var>&, WBC::NativeFunctionCompletion complete)
            {
                proc.requestReset();
                complete (juce::var());
            })
            .withNativeFunction ("setMouse", [&proc] (const juce::Array<juce::var>& a, WBC::NativeFunctionCompletion complete)
            {
                if (a.size() >= 3) proc.setMouse ((float) (double) a[0], (float) (double) a[1], (bool) a[2]);
                complete (juce::var());
            });
    }
}

//==============================================================================
BreakoutMidiEditor::BreakoutMidiEditor (BreakoutMidiProcessor& p)
    : juce::AudioProcessorEditor (&p),
      proc (p),
      webView (makeOptions (p, [this] (const juce::String& url) { return getResource (url); }))
{
    addAndMakeVisible (webView);
    setResizable (true, true);
    setResizeLimits (640, 420, 4096, 2400);
    setSize (1040, 680);

    lastStateEpoch = p.getStateEpoch();
    webView.goToURL (juce::WebBrowserComponent::getResourceProviderRoot());
    startTimerHz (60);
}

BreakoutMidiEditor::~BreakoutMidiEditor() { stopTimer(); }

void BreakoutMidiEditor::resized() { webView.setBounds (getLocalBounds()); }

//==============================================================================
void BreakoutMidiEditor::timerCallback()
{
    // Host restored state externally (undo / preset / project load): refresh UI
    if (proc.getStateEpoch() != lastStateEpoch)
    {
        lastStateEpoch = proc.getStateEpoch();
        webView.emitEventIfBrowserIsVisible ("restoreState", proc.getRestoreVar());
    }

    // The sim auto-loaded a level (edge/brick behaviour): sync the UI's active level
    if (const int lv = proc.takeActiveLevelChanged(); lv >= 0)
    {
        auto* o = new juce::DynamicObject(); o->setProperty ("index", lv);
        webView.emitEventIfBrowserIsVisible ("activeLevelChanged", juce::var (o));
    }
    if (proc.takeReloadPulse() > 0)
        webView.emitEventIfBrowserIsVisible ("levelReload", juce::var());

    // Host MIDI in -> UI held notes (every tick)
    BreakoutMidiProcessor::MidiInEvent e;
    while (proc.popMidiIn (e))
    {
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("note", e.note);
        obj->setProperty ("vel",  e.vel);
        obj->setProperty ("on",   e.on);
        webView.emitEventIfBrowserIsVisible ("midiIn", juce::var (obj));
    }

    // Render snapshot -> UI. Balls move every frame (60fps); bricks are static
    // so they only need ~20fps (and JS caches them to avoid per-frame rebuilds).
    const auto snap = proc.getRenderSnapshot();

    juce::Array<juce::var> balls;
    balls.ensureStorageAllocated ((int) snap.balls.size() * 4);
    for (const auto& b : snap.balls) { balls.add (b.x); balls.add (b.y); balls.add (b.vx); balls.add (b.vy); }

    auto* o = new juce::DynamicObject();
    o->setProperty ("playing", snap.playing);
    o->setProperty ("vw", getWidth()); // logical width: lets JS detect host DPI double-zoom
    o->setProperty ("bpm", (double) proc.getLastBpm()); // live host tempo for the sync readout
    o->setProperty ("balls", juce::var (balls));

    if ((frameCounter % 3) == 0)
    {
        juce::Array<juce::var> bricks;
        bricks.ensureStorageAllocated ((int) snap.bricks.size() * 6);
        for (const auto& b : snap.bricks)
        {
            bricks.add (b.slotId); bricks.add (b.cx); bricks.add (b.cy);
            bricks.add (b.alive ? 1 : 0); bricks.add (b.hitsLeft); bricks.add (b.flash);
        }
        o->setProperty ("bricks", juce::var (bricks));
    }
    ++frameCounter;

    webView.emitEventIfBrowserIsVisible ("simState", juce::var (o));
}

//==============================================================================
namespace
{
    juce::String mimeForExtension (const juce::String& path)
    {
        const auto ext = path.fromLastOccurrenceOf (".", false, false).toLowerCase();
        if (ext == "html" || ext == "htm")  return "text/html";
        if (ext == "css")                   return "text/css";
        if (ext == "js"  || ext == "mjs")   return "text/javascript";
        if (ext == "json")                  return "application/json";
        if (ext == "svg")                   return "image/svg+xml";
        if (ext == "png")                   return "image/png";
        if (ext == "jpg" || ext == "jpeg")  return "image/jpeg";
        if (ext == "gif")                   return "image/gif";
        if (ext == "webp")                  return "image/webp";
        if (ext == "woff2")                 return "font/woff2";
        if (ext == "woff")                  return "font/woff";
        if (ext == "ttf")                   return "font/ttf";
        if (ext == "otf")                   return "font/otf";
        return "application/octet-stream";
    }
}

// Serves any file bundled via juce_add_binary_data by its original filename,
// so index.html can reference assets with plain URLs, e.g. url("orbitron.woff2").
// Everything is embedded in the DLL; nothing is read from disk.
std::optional<juce::WebBrowserComponent::Resource>
BreakoutMidiEditor::getResource (const juce::String& url)
{
    const auto path = (url == "/" ? juce::String ("index.html")
                                  : url.fromFirstOccurrenceOf ("/", false, false))
                          .upToFirstOccurrenceOf ("?", false, false); // strip any ?cachebust

    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
    {
        const auto* resName = BinaryData::namedResourceList[i];
        if (path == juce::String (BinaryData::getNamedResourceOriginalFilename (resName)))
        {
            int size = 0;
            const auto* raw = reinterpret_cast<const std::byte*> (BinaryData::getNamedResource (resName, size));
            std::vector<std::byte> data (raw, raw + size);
            return juce::WebBrowserComponent::Resource { std::move (data), mimeForExtension (path) };
        }
    }
    return std::nullopt;
}
