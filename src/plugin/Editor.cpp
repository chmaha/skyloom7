// Skyloom 7 - true stereo convolution reverb
// Copyright (C) 2026 chmaha, GPL-3.0-or-later

#include "Editor.h"
#include "gui/Banks.hpp"
#include <cmath>

namespace skyloom
{
using namespace juce;
using namespace concert7;

namespace
{
const char* idOf (int k)
{
    switch (k)
    {
        case 0: return ParamID::mix;           case 1: return SkyID::level;          case 2: return ParamID::decay;
        case 3: return ParamID::lowFreq;       case 4: return ParamID::lowMult;      case 5: return ParamID::highFreq;
        case 6: return ParamID::highMult;      case 9: return SkyID::width;          case 10: return ParamID::predelay;
        case 11: return SkyID::loShelfFreq;    case 12: return SkyID::loShelfGain;   case 13: return SkyID::hiShelfFreq;
        case 14: return SkyID::hiShelfGain;    case 17: return SkyID::gateAmount;    case 18: return SkyID::gateAttack;
        case 19: return SkyID::gateRelease;    case 20: return ParamID::decayMode;   case 21: return ParamID::smooth;
        case 22: return ParamID::irOffset;     case 23: return ParamID::erPattern;   case 24: return ParamID::erRolloff;
        case 25: return ParamID::lateRolloff;  case 26: return ParamID::delayTime;   case 27: return ParamID::delayLevel;
        case 28: return ParamID::delaySync;    case 29: return ParamID::delayNote;
        case 34: return ParamID::duckSidechain; case 35: return ParamID::predelaySync; case 36: return ParamID::predelayNote;
        case 38: return SkyID::input;          case 39: return ParamID::gain;        case 40: return ParamID::early;
        case 41: return ParamID::late;         case 42: return SkyID::vlfLevel;      case 43: return SkyID::vlfTime;
        case 44: return ParamID::duckAmount;   case 45: return ParamID::duckThreshold; case 46: return ParamID::duckRelease;
        case 47: return SkyID::eqOn;           case 48: return SkyID::eqLoCutOn;     case 49: return SkyID::eqLoCutFreq;
        case 50: return SkyID::eqLowOn;        case 51: return SkyID::eqLowShelf;    case 52: return SkyID::eqLowFreq;
        case 53: return SkyID::eqLowGain;      case 54: return SkyID::eqLowQ;        case 55: return SkyID::eqMidOn;
        case 56: return SkyID::eqMidFreq;      case 57: return SkyID::eqMidGain;     case 58: return SkyID::eqMidQ;
        case 59: return SkyID::eqHighOn;       case 60: return SkyID::eqHighShelf;   case 61: return SkyID::eqHighFreq;
        case 62: return SkyID::eqHighGain;     case 63: return SkyID::eqHighQ;       case 64: return SkyID::eqHiCutOn;
        case 65: return SkyID::eqHiCutFreq;    case 69: return ParamID::hallOn;
        case 70: return ParamID::hallVolume;   case 71: return ParamID::hallAbsorption; case 72: return ParamID::distOn;
        case 73: return ParamID::distance;     case 74: return ParamID::distWidth;   case 75: return ParamID::distMic;
        case 76: return ParamID::directHighs;  case 77: return ParamID::directAir;   case 81: return SkyID::duckMode;
        case 79: return ParamID::directDelay;  case 80: return ParamID::directGap;
        case ambience::GuiSurround::kMode: return SurID::mode;
        case ambience::GuiSurround::kXfeed: return SurID::xfeed;
        case ambience::GuiSurround::kXdelay: return SurID::xdelay;
        case ambience::GuiSurround::kToCentre: return SurID::toCentre;
        case ambience::GuiSurround::kHardCentre: return SurID::hardCentre;
        case ambience::GuiSurround::kFlip: return SurID::flip;
        default:
            if (k >= ambience::GuiSurround::kTrim0 && k < ambience::GuiSurround::kTrim0 + 6) return SurID::trim[k - ambience::GuiSurround::kTrim0];
            if (k >= ambience::GuiSurround::kDelay0 && k < ambience::GuiSurround::kDelay0 + 6) return SurID::delay[k - ambience::GuiSurround::kDelay0];
            if (k >= ambience::GuiSurround::kWidth0 && k < ambience::GuiSurround::kWidth0 + 6) return SurID::width[k - ambience::GuiSurround::kWidth0];
            return nullptr;
    }
}

constexpr int kEarlyLate = ambience::GuiParams::kEarlyLate;
constexpr int kEarly = 40, kLate = 41;
constexpr double kBalanceRangeDb = -kLevelOffDb;

float meterPos (double peak)
{
    static const double bp[9] = { -60, -48, -24, -12, -6, -3, 0, 3, 6 };
    const double db = 20.0 * std::log10 (std::max (peak, 1e-9));
    if (db <= bp[0]) return 0.0f;
    if (db >= bp[8]) return 1.0f;
    for (int i = 0; i < 8; ++i)
        if (db <= bp[i + 1]) return (float) ((i + (db - bp[i]) / (bp[i + 1] - bp[i])) / 8.0);
    return 1.0f;
}

String dbText (double db) { return String (std::abs (db), 1) + " dB"; }
}

SkyloomEditor::SkyloomEditor (SkyloomProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    for (int k = 0; k < ambience::GuiParams::kCount; ++k)
        if (const char* id = idOf (k))
            params[(size_t) k] = proc.getAPVTS().getParameter (id);
    buildBank();
    gui = std::make_unique<ambience::HexGui> (bank, *this);
    gui->setProgram (std::min (bank.numPrograms - 1, proc.getCurrentProgram()));
    gui->setTheme (proc.theme.load());
    lastTheme = proc.theme.load();
    gui->setLock (proc.getShared().isKept (ParamGroup::Output));
    lastLock = gui->locked();
    ambience::loadGuiFonts (gfx);
    setResizable (true, false);
    applyConstraints();
    setSize (gui->designWidth(), gui->designHeight());
    setWantsKeyboardFocus (false);
    startTimerHz (30);
}

SkyloomEditor::~SkyloomEditor()
{
    stopTimer();
    PopupMenu::dismissAllActiveMenus();
}

void SkyloomEditor::buildBank()
{
    names.clear();
    cats.clear();
    catPtrs.clear();
    programs.clear();
    const auto& lib = proc.library();
    const auto categories = lib.getCategories();
    cats.push_back ("All");
    for (const auto& c : categories) cats.push_back (c.toStdString());
    const auto& progs = lib.getPrograms();
    names.reserve (progs.size() + 1);
    for (const auto& pr : progs)
        names.push_back ((String (pr.number).paddedLeft ('0', 2) + " " + pr.name).toStdString());
    if (names.empty())
    {
        cats.push_back ("No IRs");
        names.push_back ("IR folder not found");
    }
    for (const auto& c : cats) catPtrs.push_back (c.c_str());
    programs.resize (names.size());
    for (size_t i = 0; i < names.size(); ++i)
    {
        programs[i].name = names[i].c_str();
        programs[i].cat = 1;
        if (i < progs.size())
            programs[i].cat = 1 + std::max (0, categories.indexOf (progs[i].category));
    }
    static const char* const setNames[] = { "Skyloom 7" };
    bank.programs = programs.data();
    bank.numPrograms = (int) programs.size();
    bank.cats = catPtrs.data();
    bank.numCats = (int) catPtrs.size();
    bank.title = &ambience::skyloomTitle();
    bank.captures = proc.getShared().hasCaptures();
    bank.capturesOn = proc.usingCaptures();
    bank.capturesOffer = ! bank.captures && ! SystemStats::getEnvironmentVariable ("SKYLOOM7_LS", {}).equalsIgnoreCase ("off");
    bank.credit = bank.capturesOn ? "LiquidSonics Fusion-IR sources for the Bricasti M7" : "Samplicity M7 impulse responses";
    bank.variant = 2;
    bank.numParams = 0;
    bank.numSets = 1;
    bank.setNames = setNames;
    bank.catSet = nullptr;
}

void SkyloomEditor::applyConstraints()
{
    const double w = gui->designWidth(), h = gui->designHeight();
    setResizeLimits ((int) (w * 0.5), (int) (h * 0.5), (int) (w * 3), (int) (h * 3));
    if (auto* c = getConstrainer()) c->setFixedAspectRatio (w / h);
}

void SkyloomEditor::paint (Graphics& g)
{
    const double ps = std::max (1.0, (double) g.getInternalContext().getPhysicalPixelScaleFactor());
    if (std::abs (ps - pixScale) > 1e-3) pixScale = ps;
    const int w = std::max (1, (int) std::lround (getWidth() * pixScale)), h = std::max (1, (int) std::lround (getHeight() * pixScale));
    gui->draw (gfx, w, h);
    if (image.getWidth() != w || image.getHeight() != h) image = Image (Image::ARGB, w, h, false);
    {
        Image::BitmapData bd (image, Image::BitmapData::writeOnly);
        const uint32_t* src = gfx.pixels();
        for (int y = 0; y < h; ++y)
        {
            auto* row = reinterpret_cast<uint32_t*> (bd.getLinePointer (y));
            for (int x = 0; x < w; ++x) row[x] = src[(size_t) y * (size_t) w + (size_t) x] | 0xff000000u;
        }
    }
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    g.drawImage (image, Rectangle<float> (0, 0, (float) getWidth(), (float) getHeight()));
}

void SkyloomEditor::resized() { repaint(); }

void SkyloomEditor::feed (const MouseEvent& e, bool left, double wheel)
{
    in.mouseX = e.position.x * pixScale;
    in.mouseY = e.position.y * pixScale;
    in.left = left;
    in.ctrl = e.mods.isCtrlDown() || e.mods.isCommandDown();
    in.wheel = wheel;
    in.now = Time::getMillisecondCounterHiRes() * 0.001;
    dragSource = &const_cast<MouseInputSource&> (e.source);
    if (gui->update (in)) repaint();
    in.wheel = 0;
}

void SkyloomEditor::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        in.right = true;
        feed (e, false, 0);
        in.right = false;
        return;
    }
    if (e.mods.isLeftButtonDown()) feed (e, true, 0);
}
void SkyloomEditor::mouseUp (const MouseEvent& e) { feed (e, false, 0); }
void SkyloomEditor::mouseDrag (const MouseEvent& e) { feed (e, e.mods.isLeftButtonDown(), 0); }
void SkyloomEditor::mouseMove (const MouseEvent& e) { feed (e, false, 0); }
void SkyloomEditor::mouseExit (const MouseEvent&)
{
    if (in.left) return;
    in.mouseX = -1000;
    in.mouseY = -1000;
    if (gui->update (in)) repaint();
}
void SkyloomEditor::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    feed (e, e.mods.isLeftButtonDown(), w.deltaY > 0 ? 1.0 : (w.deltaY < 0 ? -1.0 : 0.0));
}

RangedAudioParameter* SkyloomEditor::at (int k) const
{
    return k >= 0 && k < ambience::GuiParams::kCount ? params[(size_t) k] : nullptr;
}

double SkyloomEditor::balance() const
{
    const double early = at (kEarly)->convertFrom0to1 (at (kEarly)->getValue());
    const double late = at (kLate)->convertFrom0to1 (at (kLate)->getValue());
    return jlimit (-1.0, 1.0, (std::min (0.0, late) - std::min (0.0, early)) / kBalanceRangeDb);
}

float SkyloomEditor::param (int k) const
{
    if (k >= ambience::GuiMeters::kBase) return k - ambience::GuiMeters::kBase < ambience::GuiMeters::kNum ? meters[(size_t) (k - ambience::GuiMeters::kBase)] : 0.0f;
    if (k == kEarlyLate) return (float) (0.5 * (1.0 + balance()));
    if (auto* p = at (k)) return p->getValue();
    return 0.0f;
}

void SkyloomEditor::beginEdit (int k)
{
    if (k == kEarlyLate) { at (kEarly)->beginChangeGesture(); at (kLate)->beginChangeGesture(); return; }
    if (auto* p = at (k)) p->beginChangeGesture();
}

void SkyloomEditor::setParam (int k, float v)
{
    if (k == kEarlyLate)
    {
        const double b = 2.0 * jlimit (0.0f, 1.0f, v) - 1.0;
        const double earlyDb = b > 0 ? -b * kBalanceRangeDb : 0.0, lateDb = b < 0 ? b * kBalanceRangeDb : 0.0;
        for (auto [pk, db] : { std::pair { kEarly, earlyDb }, std::pair { kLate, lateDb } })
        {
            auto* p = at (pk);
            const float nv = p->convertTo0to1 ((float) db);
            if (p->getValue() != nv) p->setValueNotifyingHost (nv);
        }
        return;
    }
    if (auto* p = at (k)) p->setValueNotifyingHost (v);
}

void SkyloomEditor::endEdit (int k)
{
    if (k == kEarlyLate) { at (kEarly)->endChangeGesture(); at (kLate)->endChangeGesture(); return; }
    if (auto* p = at (k)) p->endChangeGesture();
}

std::string SkyloomEditor::valueText (int k, double v) const
{
    if (k == kEarlyLate)
    {
        const double b = 2.0 * v - 1.0;
        if (std::abs (b) < 0.002) return "As Recorded";
        if (b <= -0.999) return "Early Only";
        if (b >= 0.999) return "Late Only";
        return ((b < 0 ? "Late -" : "Early -") + dbText (std::abs (b) * kBalanceRangeDb)).toStdString();
    }
    auto* p = at (k);
    if (p == nullptr) return {};
    if (auto* c = dynamic_cast<AudioParameterChoice*> (p))
    {
        const int i = jlimit (0, c->choices.size() - 1, roundToInt (v * (c->choices.size() - 1)));
        if (k == 20)
        {
            static const char* const shortModes[] = { "Sabine", "Proportional", "Constant", "Stretch", "Original" };
            if (i < 5) return shortModes[i];
        }
        return c->choices[i].upToFirstOccurrenceOf (" (", false, false).toStdString();
    }
    return p->getText ((float) v, 0).toStdString();
}

float SkyloomEditor::defaultValue (int k) const
{
    if (k == kEarlyLate) return 0.5f;
    auto* p = at (k);
    if (p == nullptr) return 0.0f;
    if (k == 2)
    {
        const float native = proc.getStatus().nativeRT;
        if (native > 0.0f) return p->convertTo0to1 (jlimit (0.2f, 30.0f, native));
    }
    return p->getDefaultValue();
}

double SkyloomEditor::centre (int k) const
{
    if (k == kEarlyLate) return 0.5;
    switch (k)
    {
        case 1: case 12: case 14: case 22: case 39: case 40: case 41: case 53: case 57: case 62: case 76:
        case 82: case 83: case 84: case 85: case 86: case 87:
            if (auto* p = at (k)) return p->convertTo0to1 (0.0f);
            return 0.0;
        case 4: case 6:
            if (auto* p = at (k)) return p->convertTo0to1 (1.0f);
            return 0.0;
        default: return 0.0;
    }
}

std::vector<std::string> SkyloomEditor::choiceNames (int k) const
{
    std::vector<std::string> out;
    if (auto* c = dynamic_cast<AudioParameterChoice*> (at (k)))
        for (const auto& s : c->choices) out.push_back (s.toStdString());
    return out;
}

ambience::SetupState SkyloomEditor::setupState() const
{
    using S = ambience::SetupState;
    auto& inst = proc.getShared().getInstaller();
    S s;
    switch (inst.getPhase())
    {
        case CapturesInstaller::Phase::Checking: s.phase = S::kChecking; break;
        case CapturesInstaller::Phase::Unpacking: s.phase = S::kUnpacking; break;
        case CapturesInstaller::Phase::Done: s.phase = S::kDone; break;
        case CapturesInstaller::Phase::Failed: s.phase = S::kFailed; break;
        case CapturesInstaller::Phase::Idle: break;
    }
    s.done = inst.getDone();
    s.total = inst.getTotal();
    s.message = inst.getMessage().toStdString();
    if (! inst.isBusy() && setupMessage.isNotEmpty())
    {
        s.phase = setupDone ? S::kDone : S::kFailed;
        s.message = setupMessage.toStdString();
    }
    if (foundArchive != File()) s.found = foundArchive.getFileName().toStdString();
    auto& shared = proc.getShared();
    s.installed = shared.hasCaptures();
    if (s.installed) s.folder = shared.getIRFolder (true).getFullPathName().toStdString();
    s.levelsCount = shared.numLevelPrograms();
    return s;
}

void SkyloomEditor::setupAction (int action)
{
    namespace A = ambience::SetupAction;
    if (action == A::kOpenPage)
        URL ("https://www.liquidsonics.com/dl/serve.php?link=https://us-east-1.linodeobjects.com/liquidsonics/fusion-ir/sources/LiquidSonics_Bricasti_M7_Fusion-IR_Sources.7z").launchInDefaultBrowser();
    else if (action == A::kOpenKnowledgeBase) URL ("https://www.liquidsonics.com/knowledge-base/").launchInDefaultBrowser();
    else if (action == A::kInstallFound) startInstall (foundArchive);
    else if (action == A::kCancel) proc.getShared().getInstaller().cancel();
    else if (action == A::kChooseArchive || action == A::kChooseFolder)
    {
        const bool folder = action == A::kChooseFolder;
        const auto downloads = File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Downloads");
        chooser = std::make_unique<FileChooser> (folder ? "Choose the folder with the LiquidSonics captures" : "Choose the LiquidSonics archive",
                                                 downloads, folder ? String() : String ("*.7z;*.zip"));
        const int flags = FileBrowserComponent::openMode | (folder ? FileBrowserComponent::canSelectDirectories : FileBrowserComponent::canSelectFiles);
        chooser->launchAsync (flags, [safe = Component::SafePointer<SkyloomEditor> (this)] (const FileChooser& fc) {
            if (safe != nullptr && fc.getResult() != File()) safe->addFromFile (fc.getResult());
        });
    }
}

void SkyloomEditor::addFromFile (const File& f)
{
    if (proc.getShared().hasCaptures() || proc.getShared().getInstaller().isBusy()) return;
    if (f.isDirectory()) useFolder (f);
    else startInstall (f);
}

void SkyloomEditor::startInstall (const File& archive)
{
    auto& shared = proc.getShared();
    if (archive == File() || shared.hasCaptures() || shared.getInstaller().isBusy()) return;
    setupMessage.clear();
    setupDone = false;
    installStarted = true;
    shared.getInstaller().start (archive, CapturesInstaller::installFolder());
}

void SkyloomEditor::useFolder (const File& folder)
{
    auto& shared = proc.getShared();
    setupDone = false;
    const auto found = CapturesInstaller::findCapturesIn (folder);
    if (found == File() || ! shared.addCaptures (found))
    {
        setupMessage = "That folder does not hold the LiquidSonics captures: bank folders such as Halls1, with head-1.flac and tail-1.flac in each program's folder.";
        return;
    }
    proc.setUseCaptures (true);
    setupDone = true;
    setupMessage = String ((int) shared.getLibrary (true).getPrograms().size()) + " programs added.";
}

void SkyloomEditor::captureState()
{
    auto& shared = proc.getShared();
    auto& inst = shared.getInstaller();
    const bool finished = inst.getPhase() == CapturesInstaller::Phase::Done;
    if (finished && ! shared.hasCaptures()) shared.addCaptures (inst.getResult());
    if (finished && installStarted && shared.hasCaptures())
    {
        proc.setUseCaptures (true);
        installStarted = false;
    }
    if (gui->setupShown() && ! shared.hasCaptures() && ! inst.isBusy() && --findTicks <= 0)
    {
        foundArchive = CapturesInstaller::findArchive();
        findTicks = 60;
    }
}

bool SkyloomEditor::isInterestedInFileDrag (const StringArray& files)
{
    if (proc.getShared().hasCaptures() || proc.getShared().getInstaller().isBusy()) return false;
    for (const auto& f : files)
        if (f.endsWithIgnoreCase (".7z") || f.endsWithIgnoreCase (".zip") || File (f).isDirectory()) return true;
    return false;
}

void SkyloomEditor::filesDropped (const StringArray& files, int, int)
{
    for (const auto& f : files)
        if (f.endsWithIgnoreCase (".7z") || f.endsWithIgnoreCase (".zip") || File (f).isDirectory())
        {
            gui->openSetup();
            addFromFile (File (f));
            repaint();
            return;
        }
}

bool SkyloomEditor::option (int which) const
{
    using namespace ambience::GuiOptions;
    if (which == kLowCpu) return proc.isLowCpu();
    if (which == kHalfRate) return proc.isUnderSampling();
    const int g = which - kKeep0;
    return g >= 0 && g < kNumParamGroups && proc.getShared().isKept ((ParamGroup) g);
}

void SkyloomEditor::setOption (int which, bool on)
{
    using namespace ambience::GuiOptions;
    if (which == kLowCpu) proc.setLowCpu (on);
    else if (which == kHalfRate) proc.setUnderSampling (on);
    else if (const int g = which - kKeep0; g >= 0 && g < kNumParamGroups)
    {
        auto& shared = proc.getShared();
        const auto bit = groupBit ((ParamGroup) g);
        shared.setKeptGroups (on ? (shared.getKeptGroups() | bit) : (shared.getKeptGroups() & ~bit));
    }
    repaint();
}

void SkyloomEditor::programChanged (int p)
{
    if (proc.library().getPrograms().empty()) return;
    proc.setCurrentProgram (p);
}

void SkyloomEditor::libraryToggled()
{
    proc.setUseCaptures (! proc.usingCaptures());
    refreshBank();
}

void SkyloomEditor::refreshBank()
{
    buildBank();
    gui->bankChanged();
    gui->setProgram (std::min (bank.numPrograms - 1, proc.getCurrentProgram()));
    repaint();
}

void SkyloomEditor::themeChanged (int t)
{
    proc.theme = t;
    lastTheme = t;
    repaint();
}

void SkyloomEditor::lockChanged (bool on)
{
    setOption (ambience::GuiOptions::kKeep0 + (int) ParamGroup::Output, on);
    lastLock = on;
}

double SkyloomEditor::sampleRate() const { return proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0; }

void SkyloomEditor::setCursorHidden (bool hidden)
{
    if (dragSource == nullptr) return;
    if (hidden)
    {
        hiddenAt = dragSource->getScreenPosition();
        cursorHidden = true;
        dragSource->enableUnboundedMouseMovement (true, false);
        return;
    }
    dragSource->enableUnboundedMouseMovement (false, false);
    if (cursorHidden) dragSource->setScreenPosition (hiddenAt);
    cursorHidden = false;
}

void SkyloomEditor::requestSize (int w, int h)
{
    const double s = getWidth() / (double) gui->designWidth();
    applyConstraints();
    setSize ((int) std::lround (w * s), (int) std::lround (h * s));
}

void SkyloomEditor::timerCallback()
{
    if (gui->wantsTimer())
    {
        in.now = Time::getMillisecondCounterHiRes() * 0.001;
        in.wheel = 0;
        if (gui->update (in)) repaint();
    }
    bool dirty = false;
    {
        const double rel = std::exp (-(1.0 / 30.0) / 0.35);
        namespace M = ambience::GuiMeters;
        double peaks[M::kMask] = {
            std::max (proc.inMeterL.take(), proc.inMeterR.take()), std::max (proc.outMeterL.take(), proc.outMeterR.take()),
            proc.wetMeter.take(), proc.vlfMeter.take() };
        for (int r = 0; r < 6; ++r)
        {
            peaks[M::kOutRow0 + r] = proc.outRowMeter[(size_t) r].take();
            peaks[M::kInRow0 + r] = proc.inRowMeter[(size_t) r].take();
        }
        meters[M::kMask] = (float) proc.rowMask.load();
        meters[M::kChannels] = (float) proc.outputChannels.load();
        for (int m = 0; m < M::kMask; ++m)
        {
            const float t = meterPos (peaks[m]), cur = meters[(size_t) m];
            meters[(size_t) m] = t > cur ? t : (float) (cur * rel + t * (1.0 - rel));
            if (meters[(size_t) m] < 1e-4f) meters[(size_t) m] = 0.0f;
        }
    }
    captureState();
    if (proc.usingCaptures() != bank.capturesOn || proc.getShared().hasCaptures() != bank.captures)
        refreshBank();
    if (bank.numPrograms > 0)
    {
        const int idx = std::min (bank.numPrograms - 1, proc.getCurrentProgram());
        if (idx != gui->program()) { gui->setProgram (idx); dirty = true; }
    }
    if (proc.theme.load() != lastTheme)
    {
        lastTheme = proc.theme.load();
        gui->setTheme (lastTheme);
        dirty = true;
    }
    const bool lockNow = proc.getShared().isKept (ParamGroup::Output);
    if (lockNow != lastLock || lockNow != gui->locked())
    {
        lastLock = lockNow;
        gui->setLock (lockNow);
        dirty = true;
    }
    for (int k = 0; k < (int) lastSeen.size(); ++k)
    {
        const float v = param (k);
        if (v != lastSeen[(size_t) k]) { lastSeen[(size_t) k] = v; dirty = true; }
    }
    if (dirty) repaint();
}

bool SkyloomEditor::showMenu (const std::vector<ambience::MenuItem>& items, double x, double y, double w, double h,
                              std::function<void (int)> done)
{
    uint32_t bg, fg, hiBg, hiFg, head;
    gui->menuColours (bg, fg, hiBg, hiFg, head);
    menuLook.setColour (PopupMenu::backgroundColourId, Colour (bg));
    menuLook.setColour (PopupMenu::textColourId, Colour (fg));
    menuLook.setColour (PopupMenu::highlightedBackgroundColourId, Colour (hiBg));
    menuLook.setColour (PopupMenu::highlightedTextColourId, Colour (hiFg));
    menuLook.setColour (PopupMenu::headerTextColourId, Colour (head));
    PopupMenu m;
    m.setLookAndFeel (&menuLook);
    for (const auto& it : items)
    {
        if (it.newColumn) m.addColumnBreak();
        if (it.header) m.addSectionHeader (it.text);
        else m.addItem (it.id, it.text, true, it.checked);
    }
    x /= pixScale; y /= pixScale; w /= pixScale; h /= pixScale;
    const auto area = localAreaToGlobal (Rectangle<int> ((int) x, (int) y, std::max (1, (int) w), std::max (1, (int) h)));
    Component::SafePointer<SkyloomEditor> self (this);
    m.showMenuAsync (PopupMenu::Options().withTargetScreenArea (area).withMinimumWidth ((int) w)
                         .withPreferredPopupDirection (PopupMenu::Options::PopupDirection::downwards),
                     [self, done] (int id) {
                         if (self == nullptr) return;
                         if (done) done (id);
                         self->repaint();
                     });
    return true;
}
}
