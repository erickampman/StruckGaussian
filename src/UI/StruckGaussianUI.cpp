// StruckGaussianUI.cpp — the modal-synthesis front end. Five grouped panels (Global, Strike, Object,
// Decay, Timbre/Output) of reusable Knob/Dropdown controls, plus a live ModalSpectrum visual that
// drives the real framework-free ModalBank core (linked via pm_framework) to draw the current
// mode layout and per-mode decay. Factory presets, and Save / Load of the patch as a preset file.

// Before DPF's headers: CoreFoundation's MacTypes.h declares a global Point, ambiguous with DGL's
// once DPF's using-declarations are in scope.
#ifndef _WIN32
#include <pwd.h>                             // presetDir: the account's home folder
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>   // the idle timer when the host has none (startIdleTimer)
#endif

#include "DistrhoUI.hpp"

#include "src/DistrhoUIInternal.hpp" // DPF's UIExporter (DPF_ROOT_DIR/distrho is on the include path)

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "DistrhoPluginInfo.h"
#include "uw/ui/BackingScale.hpp" // uw-ui: the shared widgets
#include "uw/ui/Dropdown.hpp"
#include "EmbeddedResources.hpp" // build-time codegen: logo PNG and help page bytes
#include "GeneratedPresets.h"     // build-time codegen from Presets/*.json (see tools/gen_presets.py)
#include "uw/ui/GroupBox.hpp"
#include "uw/ui/HeaderButton.hpp"
#include "uw/ui/HelpButton.hpp"
#include "uw/dgl/HelpWindow.hpp"   // uw-core: the help page in its own window
#include "uw/dgl/VersionText.hpp"   // uw-core: the version in the header
#include "uw/ui/Knob.hpp"
#include "uw/ui/Logo.hpp"
#include "uw/ui/PopupMenu.hpp"
#include "PresetKeys.hpp"         // param -> preset-JSON key map, shared with the dumper
#include "PresetDump.hpp"         // dev-only JSON patch dumper (no-op unless STRUCKGAUSSIAN_PRESET_DUMP=1)
#include "PresetFile.hpp"         // Save / Load: the patch as preset JSON

#include "ModalBank.hpp"        // framework-free core, for the spectrum visual
#include "ModalCloud.hpp"       // the Gaussian mode cloud, as ModalBankModule draws it
#include "ModalMaterials.hpp"   // kModalStretchValues
#include "RingMod.hpp"          // the ring mod's sidebands, as ModalBankModule makes them
#include "CPPTypes.hpp"         // DEFAULT_SAMPLE_RATE (the UIExporter's nominal rate below)
#include "StruckGaussianParams.h"
#include "plugin_gui.h"         // the C seam to src/plugin.cpp (the raw CLAP plugin)

START_NAMESPACE_DISTRHO

using namespace struckgaussian;  // params (kParams, ParamIndex)

using DGL_NAMESPACE::Color;
using DGL_NAMESPACE::Dropdown;
using DGL_NAMESPACE::GroupBox;
using DGL_NAMESPACE::HeaderButton;
using DGL_NAMESPACE::HelpButton;
using DGL_NAMESPACE::Knob;
using DGL_NAMESPACE::Logo;
using DGL_NAMESPACE::PopupMenu;
using DGL_NAMESPACE::uiTheme;

// Category accent palette (struck-instrument scheme): global=steel, strike=amber, object=green,
// decay=violet, output=copper. Reused for panels, knobs, and the spectrum.
static inline Color colGlobal() { return Color(150, 166, 182); }
static inline Color colStrike() { return Color(214, 168, 92);  }
static inline Color colObject() { return Color(120, 190, 140); }
static inline Color colDecay()  { return Color(168, 140, 214); }
static inline Color colOutput() { return Color(214, 132, 96);  }
static inline Color colExpression() { return Color(96, 186, 196); }
static inline Color colRing()   { return Color(206, 120, 168); }

// --------------------------------------------------------------------------------------------
// ModalSpectrum — draws the current bank as vertical bars: x = mode frequency (log), height =
// the amplitude each mode starts at (Focus included), opacity =
// relative decay time (T60), so a long-ringing mode draws more solid. A thin line marks the
// fundamental, since a cloud puts modes below it as well as above. With Ring up, each mode's ring-mod
// sidebands draw as thinner bars in the Ring colour: one pair from Ring, a series running on from
// there with Ring Fb (RingMod.hpp). Those are binned one per pixel column, the loudest kept, so a dense
// feedback spectrum costs one bar per pixel however many sidebands land there.
// It owns a ModalBank core and reconfigures it from the modal params on every relevant change.
class ModalSpectrum : public NanoSubWidget
{
public:
    explicit ModalSpectrum(Widget* parent) : NanoSubWidget(parent)
    {
        fBank.setSampleRate(48000.0);
        fHasFont = loadSharedResources(); // DPF's bundled DejaVu Sans for this NanoVG context
        recompute();
    }

    // Push the modal params the visual depends on, then recompute the mode layout.
    // With Reseed on every note draws its own cloud; this shows the Seed's.
    void update(float centre, float width, int seed, bool keepFund, int modes, int stretchIdx,
                float pitchOct, float decayT60, float dampTilt,
                float focus, float focusCtr, float focusWid, float ringLevel, float ringPitch,
                float ringFeedback)
    {
        fCentre = centre; fWidth = width; fSeed = seed; fKeepFund = keepFund;
        fModes = modes; fStretchIdx = stretchIdx; fPitch = pitchOct;
        fDecayT60 = decayT60; fDampTilt = dampTilt;
        fFocus = focus; fFocusCtr = focusCtr; fFocusWid = focusWid;
        fRingLevel = ringLevel; fRingPitch = ringPitch; fRingFeedback = ringFeedback;
        recompute();
        repaint();
    }

protected:
    void onNanoDisplay() override
    {
        const float w = getWidth(), h = getHeight();

        // Panel background + border.
        beginPath(); roundedRect(0, 0, w, h, 6); fillColor(Color(42, 34, 26)); fill();
        beginPath(); roundedRect(0.5f, 0.5f, w - 1, h - 1, 6);
        strokeColor(Color(74, 62, 48)); strokeWidth(1.0f); stroke();

        const float padX = 12, padTop = 10, padBot = 16;
        const float x0 = padX, x1 = w - padX, y1 = h - padBot;
        const float plotH = h - padTop - padBot;
        if (fCount <= 0 || plotH <= 4) return;

        // Log-frequency axis centred on the fundamental, so the f0 line stays put while Width or Centre
        // move the modes: it reaches the furthest mode on either side (at least an octave each way, with
        // a little headroom).
        const float c    = std::log2(fF0);
        const float half = 1.1f * std::max({ 1.0f, std::log2(fMaxFreq) - c, c - std::log2(fMinFreq) });
        const float fLo  = c - half, fHi = c + half;

        // The fundamental: a thin line under the bars, labelled at the top.
        {
            const float px = x0 + (std::log2(fF0) - fLo) / (fHi - fLo) * (x1 - x0);
            beginPath(); moveTo(px, padTop); lineTo(px, y1 + 3);
            strokeColor(Color(150, 154, 162, 0.55f)); strokeWidth(1.0f); stroke();
            if (fHasFont)
            {
                fontFace(NANOVG_DEJAVU_SANS_TTF);
                fontSize(std::clamp(h * 0.075f, 9.0f, 13.0f));
                textAlign(ALIGN_LEFT | ALIGN_TOP);
                fillColor(Color(150, 154, 162));
                text(px + 3, padTop - 2, "f0", nullptr);
            }
        }

        // Baseline.
        beginPath(); moveTo(x0, y1 + 3); lineTo(x1, y1 + 3);
        strokeColor(Color(70, 74, 82)); strokeWidth(1.0f); stroke();

        // Ring sidebands first, so the modes draw over any that land on them: binned per pixel
        // column, the loudest in each kept (with its T60, for the opacity).
        if (fSideCount > 0)
        {
            const int cols = std::max(1, static_cast<int>(x1 - x0) + 1);
            fColAmp.assign(cols, 0.0f);
            fColT60.assign(cols, 0.0f);
            for (int i = 0; i < fSideCount; ++i)
            {
                const float lf = std::log2(fSideFreq[i]);
                if (lf < fLo || lf > fHi) continue;
                const int c = std::clamp(static_cast<int>((lf - fLo) / (fHi - fLo) * (x1 - x0) + 0.5f), 0, cols - 1);
                if (fSideAmp[i] > fColAmp[c]) { fColAmp[c] = fSideAmp[i]; fColT60[c] = fSideT60[i]; }
            }
            Color side = colRing();
            for (int c = 0; c < cols; ++c)
            {
                if (fColAmp[c] <= 0.0f) continue;
                const float amp = std::clamp(fColAmp[c] / fAmpMax, 0.02f, 1.0f);
                const float bh  = amp * plotH;
                side.alpha = 0.3f + 0.5f * std::clamp(fColT60[c] / fT60Max, 0.0f, 1.0f);
                beginPath(); rect(x0 + c - 0.75f, y1 - bh, 1.5f, bh);
                fillColor(side); fill();
            }
        }

        for (int i = 0; i < fCount; ++i)
        {
            const float fx  = (std::log2(fFreq[i]) - fLo) / (fHi - fLo);
            const float px  = x0 + fx * (x1 - x0);
            const float amp = std::clamp(fAmp[i] / fAmpMax, 0.02f, 1.0f);
            const float dec = std::clamp(fT60[i] / fT60Max, 0.0f, 1.0f);
            const float bh  = amp * plotH;

            // Longer-ringing modes draw more opaque; the cap dot keeps quiet modes visible.
            Color bar = fAccent; bar.alpha = 0.35f + 0.55f * dec;
            beginPath(); rect(px - 1.5f, y1 - bh, 3.0f, bh);
            fillColor(bar); fill();
            beginPath(); circle(px, y1 - bh, 2.2f); fillColor(Color(240, 244, 248)); fill();
        }
    }

private:
    void recompute()
    {
        // Fundamental for the display only: a nominal C3 transposed by the Pitch offset.
        const float f0 = 130.81f * std::exp2(fPitch);
        fF0 = f0;
        fBank.setFundamental(f0);
        fBank.setStretch(kModalStretchValues[std::clamp(fStretchIdx, 0, kModalStretchCount - 1)]);
        fBank.setDecayT60(fDecayT60);
        fBank.setDampTilt(fDampTilt);
        fBank.setPositionWeighting(false);   // as ModalBankModule
        fCloud.count = ModalCloud::generate(fModes, fCentre, fWidth, (uint32_t)std::max(1, fSeed),
                                            fKeepFund, fCloudModes, ModalBank::kMaxModes,
                                            fFocus, fFocusCtr, fFocusWid);
        fBank.setMaterial(fCloud);
        fBank.setModeCount(fCloud.count);
        fBank.invalidate();
        fBank.prepare();

        fCount = std::min(fBank.activeModes(), (int)ModalBank::kMaxModes);
        fMinFreq = 1e9f; fMaxFreq = 1.0f; fT60Max = 1e-4f; fAmpMax = 1e-6f;
        for (int i = 0; i < fCount; ++i)
        {
            fFreq[i] = fBank.modeFrequency(i);
            fT60[i]  = fBank.modeT60(i);
            fAmp[i]  = fBank.modeAmplitude(i);
            fAmpMax  = std::max(fAmpMax, fAmp[i]);
            fMinFreq = std::min(fMinFreq, fFreq[i]);
            fMaxFreq = std::max(fMaxFreq, fFreq[i]);
            fT60Max  = std::max(fT60Max, fT60[i]);
        }
        if (fCount <= 0) { fMinFreq = 100.0f; fMaxFreq = 1000.0f; }

        // Ring sidebands. The sine tracks the note but not the Pitch transpose, so on the nominal C3
        // it sits at C3 + Ring Pitch. ringSpectrum gives each mode's components at f + k fRing; a
        // negative frequency folds back through 0 Hz, and above Nyquist it aliases back down, as it
        // does in the audio. With Ring Fb the loop also changes each mode's own level (more on low
        // modes than high), so the mode bars are rescaled by it too; the bars stay relative to the
        // loudest mode, so the overall rise in level is not shown. Components under 0.005 of the
        // loudest are dropped (a bar's floor is 0.02). The axis widens to take in the first order, but
        // not below 20 Hz, where a near-zero difference would squash everything else; higher orders
        // draw where they fall inside it.
        fSideCount = 0;
        if (fRingLevel > 0.0f || fRingFeedback > 0.0f)
        {
            const float fRing = 130.81f * std::exp2(fRingPitch);
            const float fs = 48000.0f, nyq = 0.5f * fs;   // fBank's rate
            auto fold = [&](float f) {
                f = std::fmod(std::fabs(f), fs);
                return f > nyq ? fs - f : f;
            };
            float (&mags)[kRingModesCap][2 * kRingOrders + 1] = fRingMags;
            fAmpMax = 1e-6f;
            for (int i = 0; i < fCount; ++i)
            {
                ringSpectrum<kRingOrders>(fRingLevel, fRingFeedback, fFreq[i], fRing, fs, mags[i]);
                fAmpMax = std::max(fAmpMax, fAmp[i] * mags[i][kRingOrders]);
            }
            for (int i = 0; i < fCount; ++i)
            {
                const float a = fAmp[i];   // the mode before the loop's gain on it
                fAmp[i] *= mags[i][kRingOrders];
                for (int k = -kRingOrders; k <= kRingOrders; ++k)
                {
                    const float amp = a * mags[i][kRingOrders + k];
                    if (k == 0 || amp < 0.005f * fAmpMax) continue;
                    const float f = fold(fFreq[i] + k * fRing);
                    if (f < 1.0f) continue;   // DC: nothing to draw on a log axis
                    fSideFreq[fSideCount] = f;
                    fSideAmp [fSideCount] = amp;
                    fSideT60 [fSideCount] = fT60[i];
                    ++fSideCount;
                    if (k == 1 || k == -1)
                    {
                        fMinFreq = std::min(fMinFreq, std::max(f, 20.0f));
                        fMaxFreq = std::max(fMaxFreq, f);
                    }
                }
            }
        }
    }

    ModalBank     fBank;
    ModalMode     fCloudModes[ModalBank::kMaxModes];
    ModalMaterial fCloud { fCloudModes, 0, "Cloud" };
    Color         fAccent = colObject();

    float fCentre = 0.0f, fWidth = 0.5f;
    int   fSeed = 1;
    bool  fKeepFund = true;
    int   fModes = 16, fStretchIdx = 9;
    float fPitch = 0.0f, fDecayT60 = 2.0f, fDampTilt = 0.9f;
    float fFocus = 0.0f, fFocusCtr = 0.0f, fFocusWid = 0.5f;
    float fRingLevel = 0.0f, fRingPitch = 0.0f;
    float fRingFeedback = 0.0f;

    int   fCount = 0;
    float fFreq[ModalBank::kMaxModes] = {};
    float fT60 [ModalBank::kMaxModes] = {};
    float fAmp [ModalBank::kMaxModes] = {};
    // ringSpectrum's truncation: at Ring 0.98 order 40 is ~1e-4, well under what a bar shows.
    static constexpr int kRingOrders = 40;
    static constexpr int kRingModesCap = ModalBank::kMaxModes;
    static constexpr int kMaxSides = 2 * kRingOrders * kRingModesCap;
    int   fSideCount = 0;
    float fSideFreq[kMaxSides] = {};
    float fSideT60 [kMaxSides] = {};
    float fSideAmp [kMaxSides] = {};
    float fRingMags[kRingModesCap][2 * kRingOrders + 1] = {};   // recompute()'s per-mode ringSpectrum
    std::vector<float> fColAmp, fColT60;   // onNanoDisplay's per-pixel bins
    float fMinFreq = 100.0f, fMaxFreq = 1000.0f, fT60Max = 1.0f, fAmpMax = 1.0f;
    float fF0 = 130.81f;
    bool  fHasFont = false;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ModalSpectrum)
};

// --------------------------------------------------------------------------------------------
class StruckGaussianUI : public UI,
                      public Knob::Callback,
                      public Dropdown::Callback,
                      public PopupMenu::Callback
{
public:
    StruckGaussianUI()
        : UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT)
    {
        setGeometryConstraints(864, 624, true, false); // lock the 1080:780 design ratio (0.8x min)
        fHasFont = loadSharedResources();               // DPF's bundled DejaVu Sans for the title

        // DPF is only the GUI layer here: UIExporter set uiData->dspPtr (our clap_plugin_t) before
        // calling createUI(), so the seam in plugin_gui.h is already usable. Reading the values
        // through it means an editor opened on a host-restored patch starts in sync instead of
        // showing the parameter defaults.
        fPlugin = static_cast<const clap_plugin_t*>(getPluginInstancePointer());
        for (uint32_t i = 0; i < kParamCount; ++i)
            fValues[i] = fPlugin != nullptr ? static_cast<float>(ss_param_value(fPlugin, i))
                                            : kParams[i].def;

        uiTheme().panel       = Color(42, 34, 26);   // brown
        uiTheme().panelBorder = Color(74, 62, 48);

        fSpectrum = std::make_unique<ModalSpectrum>(this);
        fLogo = std::make_unique<Logo>(this, EmbeddedResources::Unlikelyware_Final_ColorData,
                                       EmbeddedResources::Unlikelyware_Final_ColorDataSize);

        fGlobalGroup = makeGroup("Global", colGlobal());
        fStrikeGroup = makeGroup("Strike", colStrike());
        fObjectGroup = makeGroup("Object", colObject());
        fDecayGroup  = makeGroup("Decay",  colDecay());
        fOutputGroup = makeGroup("Timbre", colOutput());
        fExpressionGroup = makeGroup("Expression", colExpression());
        fRingGroup = makeGroup("Ring", colRing());
        // The top row's panels lay their controls out two rows deep, so the spectrum beside them
        // gets the width they give up.
        for (GroupBox* g : { fStrikeGroup.get(), fRingGroup.get() })
            g->setRows(2);

        // Build each param control into its panel, in panel order.
        for (uint32_t i = 0; i < kParamCount; ++i)
        {
            GroupBox* g = groupFor(i);
            if (isDropdownParam(i))
            {
                auto d = std::make_unique<Dropdown>(g, this);
                d->setId(i);
                d->setLabel(kParams[i].name);
                d->setChoices(choicesForWidget(i));
                d->setIndex(static_cast<int>(fValues[i] + 0.5f));   // fValues came from the seam
                g->addControl(d.get());
                fDropdowns[i] = std::move(d);
            }
            else
            {
                const ParamSpec& s = kParams[i];
                auto k = std::make_unique<Knob>(g, this);
                k->setId(i);
                k->setLabel(s.name);
                k->setAccentColor(accentFor(i));
                k->configure(s.min, s.max, s.logarithmic, s.def);
                k->setInteger(s.integer);
                if (hasNeutralPoint(i)) k->setOrigin(s.def);
                k->setRealValue(fValues[i], false);                 // fValues came from the seam
                k->setFormatter(formatterFor(i));
                g->addControl(k.get());
                fKnobs[i] = std::move(k);
            }
        }
        // Global's two dropdowns share one column, MPE under Voices.
        fGlobalGroup->stackUnder(fDropdowns[kParamVoiceMode].get(), fDropdowns[kParamMpe].get());
        // Strike: the dropdowns in one column, Strike over Contact, and the velocity knobs side by
        // side under Hardness: Strike | Hardness | (empty) over Contact | Vel>Level | Vel>Hard.
        fStrikeGroup->arrange({ fDropdowns[kParamStrikeType].get(), fKnobs[kParamHardness].get(), nullptr,
                                fDropdowns[kParamContactMode].get(), fKnobs[kParamVelToLevel].get(),
                                fKnobs[kParamVelToHardness].get() });
        // Ring: the two levels side by side, Ring Pitch under Ring.
        fRingGroup->arrange({ fKnobs[kParamRingLevel].get(), fKnobs[kParamRingFeedback].get(),
                              fKnobs[kParamRingPitch].get(), nullptr });

        // Preset selector: applies to the whole patch, so it's parented to the UI (like fMenu)
        // and sits in the header strip, not in a GroupBox. Shares the generic Dropdown/PopupMenu
        // plumbing every other dropdown uses; menuSelected() tells it apart via kPresetDropdownId.
        fPresetDropdown = std::make_unique<Dropdown>(this, this);
        fPresetDropdown->setId(kPresetDropdownId);
        fPresetDropdown->setLabel("Preset");
        {
            std::vector<std::string> names;
            for (int i = 0; i < kPresetCount; ++i) names.push_back(kPresets[i].name);
            fPresetDropdown->setChoices(names);
        }
        fPresetDropdown->setPlaceholder("--");
        fPresetDropdown->setIndex(-1); // no preset selected until the user picks one

        // help.md shows the logo as "Unlikelyware.png".
        fHelpButton = std::make_unique<HelpButton>(this, [this] {
            fHelp.open(*this, "StruckGaussian Help", EmbeddedResources::helpData, EmbeddedResources::helpDataSize,
                       {{"Unlikelyware.png", EmbeddedResources::Unlikelyware_Final_ColorData,
                         EmbeddedResources::Unlikelyware_Final_ColorDataSize}});
        });
        fHelpButton->setLabel("Help");

        // Save / Load the patch as a preset file (PresetFile.hpp), through the system file dialog.
        fSaveButton = std::make_unique<HeaderButton>(this, "Save", [this] { browseForPreset(true); });
        fLoadButton = std::make_unique<HeaderButton>(this, "Load", [this] { browseForPreset(false); });

        fMenu = std::make_unique<PopupMenu>(this, this); // created last → draws on top

        pushSpectrum();
        layout();
    }

protected:
    /* -- host -> UI ------------------------------------------------------- */
    void parameterChanged(uint32_t index, float value) override
    {
        if (index >= kParamCount) return;
        fValues[index] = value;
        if (fKnobs[index])     { fKnobs[index]->setRealValue(value, false); fKnobs[index]->repaint(); }
        if (fDropdowns[index])   fDropdowns[index]->setIndex(static_cast<int>(value + 0.5f));
        if (affectsSpectrum(index)) pushSpectrum();
    }

    /* -- knob -> host ----------------------------------------------------- */
    void knobDragStarted(Knob* k) override  { editParameter(k->getId(), true); }
    void knobDragFinished(Knob* k) override { editParameter(k->getId(), false); }
    void knobValueChanged(Knob* k, float v) override
    {
        const uint32_t id = k->getId();
        fValues[id] = v;
        setParameterValue(id, v);
        if (affectsSpectrum(id)) pushSpectrum();
    }

    /* -- dropdown + menu -------------------------------------------------- */
    void dropdownClicked(Dropdown* d) override
    {
        int x, y, w, h;
        d->boxRect(x, y, w, h);
        fMenu->openFor(d->getId(), d->choices(), d->index(), x, y + h, y, w,
                       static_cast<int>(getHeight()));
    }
    // A click outside the plugin window never reaches us, so treat losing focus to the host (or
    // another app) as "clicked elsewhere" and close any open menu. Clicks inside the window are
    // handled by the menu itself.
    void uiFocus(bool focus, DGL_NAMESPACE::CrossingMode mode) override
    {
        UI::uiFocus(focus, mode);
        if (!focus && fMenu != nullptr)
            fMenu->dismiss();
    }

    void menuSelected(PopupMenu* menu, int index) override
    {
        const uint32_t id = menu->tag();
        if (id == kPresetDropdownId) { applyPreset(index); return; }
        if (id >= kParamCount) return;
        editParameter(id, true);
        setParameterValue(id, static_cast<float>(index));
        editParameter(id, false);
        fValues[id] = static_cast<float>(index);
        if (fDropdowns[id]) fDropdowns[id]->setIndex(index);
        if (affectsSpectrum(id)) pushSpectrum();
    }

    // Apply every param the preset has a value for (looked up by "module.item" key via kPresetKeys —
    // the same mapping PresetFile.hpp uses to write these files). Params the preset doesn't mention
    // keep their current value; values are clamped to the param's range, since a loaded file may
    // come from anywhere. parameterChanged() already syncs the widget and the spectrum for each
    // param, so it's reused here instead of duplicating that dispatch.
    template <typename Find>
    void applyPresetValues(Find find)
    {
        for (uint32_t i = 0; i < kParamCount; ++i)
        {
            const std::string key = std::string(kPresetKeys[i].module) + "." + kPresetKeys[i].item;
            float v;
            if (!find(key, v)) continue;
            v = std::clamp(v, kParams[i].min, kParams[i].max);
            if (kParams[i].integer) v = std::round(v);
            editParameter(i, true);
            setParameterValue(i, v);
            editParameter(i, false);
            parameterChanged(i, v); // updates fValues[i], the widget, and the spectrum
        }
    }

    void applyPreset(int index)
    {
        if (index < 0 || index >= kPresetCount) return;
        const PresetEntry& preset = kPresets[index];
        applyPresetValues([&](const std::string& key, float& v) {
            for (int j = 0; j < preset.count; ++j)
                if (key == preset.values[j].key) { v = preset.values[j].value; return true; }
            return false;
        });
        if (fPresetDropdown) fPresetDropdown->setIndex(index);
        fPatchName = preset.name; // Save offers it as the file name
    }

    /* -- Save / Load ------------------------------------------------------ */
    // The dialog is asynchronous: openFileBrowser() returns at once and the chosen path arrives in
    // uiFileBrowserSelected(), so fBrowsing remembers which of the two asked. A second click opens
    // a new dialog in place of one still open (DPF closes the old one), so a result that never
    // arrives can't leave the buttons dead.
    enum class Browse { None, Save, Load };

    void browseForPreset(bool saving)
    {
        const std::string dir = presetDir();
        const std::string defaultName = (fPatchName.empty() ? std::string("Untitled") : fPatchName) + ".json";
        FileBrowserOptions opts;
        opts.saving      = saving;
        opts.title       = saving ? "Save StruckGaussian Patch" : "Load StruckGaussian Patch";
        opts.startDir    = dir.empty() ? nullptr : dir.c_str();
        opts.defaultName = saving ? defaultName.c_str() : nullptr;
        opts.extension   = saving ? nullptr : "json";
        fBrowsing = saving ? Browse::Save : Browse::Load;
        if (!openFileBrowser(opts))
            fBrowsing = Browse::None;
    }

    void uiFileBrowserSelected(const char* filename) override
    {
        const Browse mode = fBrowsing;
        fBrowsing = Browse::None;
        if (filename == nullptr || filename[0] == '\0') return; // cancelled

        namespace fs = std::filesystem;
        fs::path path(filename);
        if (mode == Browse::Save)
        {
            if (!path.has_extension()) path += ".json";
            const std::string name = path.stem().string();
            if (!writePresetFile(path.string(), fValues, name))
            {
                std::fprintf(stderr, "[StruckGaussian] could not save %s\n", path.string().c_str());
                showStatus("Couldn't save");
                return;
            }
            showPatchName(name);
        }
        else if (mode == Browse::Load)
        {
            PresetFileData data;
            if (!readPresetFile(path.string(), data))
            {
                std::fprintf(stderr, "[StruckGaussian] %s is not a StruckGaussian preset\n",
                             path.string().c_str());
                showStatus("Couldn't load");
                return;
            }
            applyPresetValues([&](const std::string& key, float& v) {
                for (const auto& kv : data.values)
                    if (key == kv.first) { v = kv.second; return true; }
                return false;
            });
            // Named as the factory presets are (tools/gen_presets.py): meta.name, else the file stem.
            const bool hasName = !data.name.empty() && data.name != "Untitled";
            showPatchName(hasName ? data.name : path.stem().string());
        }
        else return;
        fLastDir = path.parent_path().string();
    }

    // A saved or loaded patch is not a factory preset: the menu shows its name, dimmed, with none
    // of the factory entries ticked.
    void showPatchName(const std::string& name)
    {
        fPatchName = name;
        if (fPresetDropdown) { fPresetDropdown->setPlaceholder(name); fPresetDropdown->setIndex(-1); }
    }

    // A failed Save / Load says so in the menu, where the patch name would go: stderr is lost in most
    // hosts. Unlike showPatchName(), it leaves the name Save offers alone.
    void showStatus(const std::string& text)
    {
        if (fPresetDropdown) { fPresetDropdown->setPlaceholder(text); fPresetDropdown->setIndex(-1); }
    }

    // The last folder used, else Documents/StruckGaussian (made on first use), else the home folder.
    // The home folder is the account's, not $HOME: in a sandboxed host process (Logic runs AUs in
    // one) $HOME is the sandbox's container. There, making the folder fails and the dialog opens on
    // the home folder; the dialog itself grants access to whatever is picked.
    std::string presetDir() const
    {
        if (!fLastDir.empty()) return fLastDir;
        namespace fs = std::filesystem;
        const char* home = nullptr;
#ifndef _WIN32
        if (const passwd* pw = getpwuid(getuid())) home = pw->pw_dir;
#endif
        if (home == nullptr) home = std::getenv("HOME");
        if (home == nullptr) home = std::getenv("USERPROFILE");
        if (home == nullptr) return "";
        std::error_code ec;
        const fs::path dir = fs::path(home) / "Documents" / "StruckGaussian";
        fs::create_directories(dir, ec);
        return ec ? std::string(home) : dir.string();
    }

    /* -- drawing / layout ------------------------------------------------- */
    void onNanoDisplay() override
    {
        const float w = getWidth(), h = getHeight();
        beginPath(); rect(0, 0, w, h); fillColor(Color(30, 24, 18)); fill();

        // Title, just to the right of the brand logo (fTitleX set in layout()).
        if (fHasFont)
        {
            const float s = w / 900.0f;
            fontFace(NANOVG_DEJAVU_SANS_TTF);
            textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
            fontSize(22 * s);
            fillColor(Color(224, 190, 150));
            text(fTitleX, 20 * s, "StruckGaussian", nullptr);
            fillColor(Color(150, 154, 162)); fontSize(12 * s);
            text(fTitleX + 172 * s, 22 * s, "modal synthesis, Gaussian modes", nullptr);
            // The version (uw-core's cmake/UwVersion.cmake), after the subtitle and before the
            // header's buttons: a dev build shows its commit.
            const float versionLimit = static_cast<float>(fSaveButton->getAbsoluteX()) - 12 * s;
            DGL_NAMESPACE::uwversion::drawAfter(*this, fTitleX + 172 * s, 22 * s, "modal synthesis, Gaussian modes",
                                                "v" STRUCKGAUSSIAN_VERSION_DISPLAY, 11 * s, 10 * s, versionLimit,
                                                Color(110, 114, 122));
        }
    }
    void onResize(const ResizeEvent& ev) override { UI::onResize(ev); layout(); }

    // Some Linux hosts (notably REAPER via pugl) don't apply the UI's initial size until the
    // event loop starts pumping, so the window loads mis-sized (top gap, bottom row clipped)
    // until a manual resize. Re-assert the default size once on the first idle tick to force
    // the host to apply correct geometry, which drives onResize() -> layout().
    // Not on macOS: there the CLAP glue below owns the size (host points x the live backing scale,
    // applySize()), and this setSize() is in PIXELS — pugl divides it by the screen's scale, so on
    // a Retina display it shrank the editor to a quarter of its area and undid any resize the host
    // had already applied.
    void uiIdle() override
    {
#ifdef DISTRHO_OS_MAC
        return;
#endif
        if (fInitialSizeNudged) return;
        fInitialSizeNudged = true;
        setSize(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT);
    }

#if STRUCKGAUSSIAN_PRESET_DUMP
    // Dev-only: press 'P' to write the current patch as JSON to $HOME (see PresetDump.hpp). fValues
    // already mirrors every param, so it's the patch snapshot.
    bool onKeyboard(const KeyboardEvent& ev) override
    {
        if (ev.press && ev.key == 'p')
        {
            const std::string path = dumpPresetToFile(fValues);
            std::fprintf(stderr, "[StruckGaussian] patch %s %s\n",
                         path.empty() ? "dump FAILED" : "dumped to", path.c_str());
            return true;
        }
        return UI::onKeyboard(ev);
    }
#endif

private:
    void layout()
    {
        const int W = getWidth(), H = getHeight();
        const float s = W / 1080.0f;
        const int M   = static_cast<int>(16 * s);
        const int hdr = static_cast<int>(52 * s); // header strip: brand + title left, preset right
        const int gap = static_cast<int>(10 * s);

        // Brand logo top-left; the title starts just to its right (used by onNanoDisplay).
        const int logoH = static_cast<int>(24 * s);
        fLogo->setHeightPreservingAspect(static_cast<float>(logoH));
        fLogo->setAbsolutePos(M, static_cast<int>(8 * s));
        fTitleX = M + static_cast<int>(fLogo->getWidth()) + static_cast<int>(12 * s);
        fMenu->setUiScale(s);

        // Preset selector, right-aligned in the header. Height fits the Dropdown's label + box
        // (16 + 26 units, scaled); it seats within the 52-unit header.
        const int presetW = static_cast<int>(200 * s);
        const int presetH = static_cast<int>(44 * s);
        fPresetDropdown->setUiScale(s);
        fPresetDropdown->setSize(static_cast<uint>(presetW), static_cast<uint>(presetH));
        fPresetDropdown->setAbsolutePos(W - M - presetW, static_cast<int>(4 * s));

        // Help, just left of the Preset menu, captioned and boxed the same way.
        const int helpW = static_cast<int>(44 * s);
        fHelpButton->setUiScale(s);
        fHelpButton->setSize(static_cast<uint>(helpW), static_cast<uint>(presetH));
        fHelpButton->setAbsolutePos(W - M - presetW - helpW, static_cast<int>(4 * s));

        // Save and Load, left of Help, their boxes level with the others'.
        const int fileW = static_cast<int>(52 * s);
        const int loadX = W - M - presetW - helpW - fileW;
        fLoadButton->setUiScale(s);
        fLoadButton->setSize(static_cast<uint>(fileW), static_cast<uint>(presetH));
        fLoadButton->setAbsolutePos(loadX, static_cast<int>(4 * s));
        fSaveButton->setUiScale(s);
        fSaveButton->setSize(static_cast<uint>(fileW), static_cast<uint>(presetH));
        fSaveButton->setAbsolutePos(loadX - fileW, static_cast<int>(4 * s));

        // 3 rows under the header. Within a row the width is split by the cells each panel needs (its
        // column count), so controls get similar widths everywhere instead of a 2-control panel taking
        // half the window. Top, its panels two control rows deep: spectrum | Strike | Ring. Middle:
        // Object | Decay. Bottom: Global | Timbre | Expression. The top row is one title strip and
        // padding short of two rows, so each of its control rows is as tall as a single row's.
        const int gridY  = hdr;
        const int gridH  = H - gridY - M;
        const int chrome = static_cast<int>(38 * s);   // a GroupBox's title strip + bottom padding
        const int rowH   = (gridH - 2 * gap + chrome) / 4;
        const int row0H  = gridH - 2 * gap - 2 * rowH;
        const int row0   = gridY, row1 = gridY + row0H + gap, row2 = row1 + rowH + gap;

        auto cells = [](const GroupBox* g) { return std::max(1, g->columnCount()); };
        struct Slot { SubWidget* widget; int cells; };
        // Lay out one row left to right, each widget's width in proportion to its cells.
        auto placeRow = [&](std::initializer_list<Slot> slots, int y, int h) {
            const int n = static_cast<int>(slots.size());
            const int rowW = W - 2 * M - (n - 1) * gap;   // the panels, without the gaps between them
            int total = 0;
            for (const Slot& slot : slots) total += slot.cells;
            int x = M, used = 0, done = 0;
            for (const Slot& slot : slots) {
                used += slot.cells;
                const int right = rowW * used / total;   // cumulative, so rounding never drifts
                slot.widget->setAbsolutePos(x, y);
                slot.widget->setSize(static_cast<uint>(right - done), static_cast<uint>(h));
                x += (right - done) + gap;
                done = right;
            }
        };
        GroupBox* panels[7] = { fGlobalGroup.get(), fStrikeGroup.get(), fObjectGroup.get(),
                                fDecayGroup.get(), fOutputGroup.get(), fExpressionGroup.get(),
                                fRingGroup.get() };
        for (GroupBox* g : panels) g->setUiScale(s);

        // The spectrum holds no controls: four cells, half the top row.
        constexpr int kSpectrumCells = 4;
        placeRow({ { fSpectrum.get(), kSpectrumCells }, { fStrikeGroup.get(), cells(fStrikeGroup.get()) },
                   { fRingGroup.get(), cells(fRingGroup.get()) } }, row0, row0H);
        placeRow({ { fObjectGroup.get(), cells(fObjectGroup.get()) },
                   { fDecayGroup.get(),  cells(fDecayGroup.get()) } }, row1, rowH);
        placeRow({ { fGlobalGroup.get(), cells(fGlobalGroup.get()) },
                   { fOutputGroup.get(), cells(fOutputGroup.get()) },
                   { fExpressionGroup.get(), cells(fExpressionGroup.get()) } }, row2, rowH);

        // Knob diameter bounded by the row height (room for label + value) and, via relayout, the
        // cell width. Dropdowns are sized to their cell by relayout(); we only set their scale.
        const float knobD = std::min(74.0f * s, rowH * 0.44f);
        for (uint32_t i = 0; i < kParamCount; ++i)
        {
            if (fKnobs[i])     fKnobs[i]->setDiameter(knobD, s);
            if (fDropdowns[i]) fDropdowns[i]->setUiScale(s);
        }
        for (GroupBox* g : panels) g->relayout();
    }

    std::unique_ptr<GroupBox> makeGroup(const char* title, Color accent)
    {
        auto g = std::make_unique<GroupBox>(this);
        g->setTitle(title);
        g->setAccentColor(accent);
        return g;
    }

    GroupBox* groupFor(uint32_t i) const
    {
        switch (i)
        {
        case kParamVoiceMode: case kParamGlide: case kParamLevel: case kParamSpread: case kParamMpe:
            return fGlobalGroup.get();
        case kParamStrikeType: case kParamHardness: case kParamVelToLevel:
        case kParamVelToHardness: case kParamContactMode:
            return fStrikeGroup.get();
        case kParamPitch: case kParamCloudCentre: case kParamCloudWidth: case kParamModeCount:
        case kParamCloudSeed: case kParamCloudReseed: case kParamCloudKeepFund: case kParamStretch:
            return fObjectGroup.get();
        case kParamDecayT60: case kParamDampTilt:
            return fDecayGroup.get();
        case kParamPressToDecay: case kParamTimbreToTilt:
            return fExpressionGroup.get();
        case kParamRingLevel: case kParamRingPitch: case kParamRingFeedback:
            return fRingGroup.get();
        default:
            return fOutputGroup.get(); // strikePos, brightness, mix
        }
    }

    // Parameters with a neutral value, which is also their default: 9 for Stretch, and 0 for the rest
    // (no effect, or the note's own pitch). Their knobs' rings fill from there, not from the minimum.
    static bool hasNeutralPoint(uint32_t i)
    {
        switch (i)
        {
        case kParamPitch: case kParamCloudCentre: case kParamStretch: case kParamFocusCentre:
        case kParamPressToDecay: case kParamTimbreToTilt: case kParamRingPitch:
            return true;
        default:
            return false;
        }
    }

    static Color accentFor(uint32_t i)
    {
        switch (i)
        {
        case kParamVoiceMode: case kParamGlide: case kParamLevel: case kParamSpread: case kParamMpe:
            return colGlobal();
        case kParamStrikeType: case kParamHardness: case kParamVelToLevel:
        case kParamVelToHardness: case kParamContactMode:
            return colStrike();
        case kParamPitch: case kParamCloudCentre: case kParamCloudWidth: case kParamModeCount:
        case kParamCloudSeed: case kParamCloudReseed: case kParamCloudKeepFund: case kParamStretch:
            return colObject();
        case kParamDecayT60: case kParamDampTilt:
            return colDecay();
        case kParamPressToDecay: case kParamTimbreToTilt:
            return colExpression();
        case kParamRingLevel: case kParamRingPitch: case kParamRingFeedback:
            return colRing();
        default:
            return colOutput();
        }
    }

    // The label lists live in StruckGaussianParams.h so the CLAP params extension reports exactly the
    // same enums; this just adapts them to the widget's std::vector<std::string> shape.
    static std::vector<std::string> choicesForWidget(uint32_t i)
    {
        std::vector<std::string> v;
        for (const char* const* c = struckgaussian::choicesFor(i); c != nullptr && *c != nullptr; ++c)
            v.emplace_back(*c);
        return v;
    }

    static bool affectsSpectrum(uint32_t i)
    {
        return i == kParamCloudCentre || i == kParamCloudWidth || i == kParamCloudSeed
            || i == kParamCloudKeepFund || i == kParamModeCount || i == kParamStretch
            || i == kParamPitch || i == kParamDecayT60 || i == kParamDampTilt
            || i == kParamFocus
            || i == kParamFocusCentre || i == kParamFocusWidth
            || i == kParamRingLevel || i == kParamRingPitch || i == kParamRingFeedback;
    }

    void pushSpectrum()
    {
        fSpectrum->update(fValues[kParamCloudCentre], fValues[kParamCloudWidth],
                          static_cast<int>(fValues[kParamCloudSeed] + 0.5f),
                          fValues[kParamCloudKeepFund] >= 0.5f,
                          static_cast<int>(fValues[kParamModeCount] + 0.5f),
                          static_cast<int>(fValues[kParamStretch] + 0.5f),
                          fValues[kParamPitch], fValues[kParamDecayT60],
                          fValues[kParamDampTilt], fValues[kParamFocus],
                          fValues[kParamFocusCentre], fValues[kParamFocusWidth],
                          fValues[kParamRingLevel], fValues[kParamRingPitch],
                          fValues[kParamRingFeedback]);
    }

    static std::function<std::string(float)> formatterFor(uint32_t i)
    {
        const std::string u = kParams[i].unit;
        const bool integer = kParams[i].integer;
        const bool isTime  = (u == "s");
        const bool fine    = (i == kParamCloudWidth);   // a unison-narrow cloud is 0.005 oct
        return [u, integer, isTime, fine](float v) {
            char b[32];
            if (integer)      std::snprintf(b, sizeof(b), "%d", static_cast<int>(v + 0.5f));
            else if (isTime)  v < 1.0f ? std::snprintf(b, sizeof(b), "%.0f ms", v * 1000.0f)
                                       : std::snprintf(b, sizeof(b), "%.2f s", v);
            else if (fine && v < 0.1f) std::snprintf(b, sizeof(b), "%.3f %s", v, u.c_str());
            else if (!u.empty()) std::snprintf(b, sizeof(b), "%.2f %s", v, u.c_str());
            else              std::snprintf(b, sizeof(b), "%.2f", v);
            return std::string(b);
        };
    }

    std::unique_ptr<ModalSpectrum> fSpectrum;
    std::unique_ptr<GroupBox>      fGlobalGroup, fStrikeGroup, fObjectGroup, fDecayGroup, fOutputGroup,
                                   fExpressionGroup, fRingGroup;
    std::unique_ptr<Knob>          fKnobs[kParamCount];
    std::unique_ptr<Dropdown>      fDropdowns[kParamCount];
    std::unique_ptr<PopupMenu>     fMenu;
    std::unique_ptr<Logo>          fLogo;
    std::unique_ptr<Dropdown>      fPresetDropdown;
    std::unique_ptr<HelpButton>    fHelpButton;
    DGL_NAMESPACE::uwhelp::HelpOpener fHelp;            // the help window, while the editor is open
    std::unique_ptr<HeaderButton>  fSaveButton, fLoadButton;
    Browse                         fBrowsing = Browse::None;
    std::string                    fPatchName;          // the saved / loaded patch, "" for none yet
    std::string                    fLastDir;            // where the last Save / Load went
    const clap_plugin_t*           fPlugin = nullptr;   // the raw CLAP plugin (see plugin_gui.h)
    float                          fValues[kParamCount];
    bool                           fHasFont = false;
    bool                           fInitialSizeNudged = false;
    int                            fTitleX = 16;

    // Sentinel id for the preset dropdown, past the real param range so menuSelected() can tell it
    // apart from a per-param dropdown.
    static constexpr uint32_t kPresetDropdownId = kParamCount;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(StruckGaussianUI)
};

UI* createUI()
{
    return new StruckGaussianUI();
}

// ================================================================================================
// CLAP `gui` extension
// ================================================================================================
// Modelled on DPF's own ClapUI (DistrhoPluginCLAP.cpp) and PlainOldSynth's UI: gui_create() only
// allocates a holder, because UIExporter cannot be constructed until the host hands us a parent
// window in set_parent(). DPF is used purely as the GUI layer — the plugin itself is the raw CLAP
// plugin in src/plugin.cpp, so parameter traffic crosses the C seam in plugin_gui.h rather than
// DPF's plugin side.

namespace {

struct GuiState {
    const clap_plugin_t* plugin = nullptr;
    std::unique_ptr<UIExporter> exporter;
    uintptr_t parentWindow = 0;
    // The editor size in the HOST's units — logical points on macOS (CLAP cocoa), pixels on X11.
    // This, not the UIExporter's pixel size, is the source of truth: the pixel size is derived from
    // it with the live scale (applySize), so it can be re-derived when the window changes screens.
    uint32_t width  = DISTRHO_UI_DEFAULT_WIDTH;
    uint32_t height = DISTRHO_UI_DEFAULT_HEIGHT;
    double appliedScale = 0.0;   // the scale the UIExporter's pixel size was last derived with
    // Timer ticks left to keep repainting after a scale change (see ss_gui_on_timer).
    int repaintTicksAfterScaleChange = 0;
    bool timerRegistered = false;
    clap_id timerId = 0;
#ifdef __APPLE__
    CFRunLoopTimerRef ownTimer = nullptr;   // when the host has no timer-support (startIdleTimer)
#endif
};

// Host units → UIExporter pixels. On macOS this is the backing scale of the window the editor is in
// RIGHT NOW, deliberately not UIExporter::getScaleFactor(): DPF caches that once, possibly from the
// wrong screen, and never updates it, while pugl maps mouse positions with the live value — see
// uw-ui's BackingScale_mac.mm. On X11, CLAP sizes are already physical pixels, so there is nothing to convert
// (matching DPF's own CLAP wrapper, which scales on macOS only).
double liveScale(const GuiState* gui)
{
#ifdef __APPLE__
    return uw_ui_backing_scale(gui->parentWindow);
#else
    (void)gui;
    return 1.0;
#endif
}

// Size the UIExporter to gui->width x gui->height host units at the live scale. pugl re-reads the
// screen's scale while doing this and re-sends the pixel size, so it also re-syncs DPF after a move
// between screens even when the size in points did not change. The UI lays itself out from its
// pixel size alone (layout(): W / 1080), so the resize is all the re-layout a scale change needs.
void applySize(GuiState* gui)
{
    if (!gui->exporter) return;
    const double scale = liveScale(gui);
    const bool scaleChanged = gui->appliedScale > 0.0 && scale != gui->appliedScale;
    gui->appliedScale = scale;
    gui->exporter->setWindowSizeFromHost(uint(std::lround(gui->width  * scale)),
                                         uint(std::lround(gui->height * scale)));
    if (scaleChanged)
        gui->repaintTicksAfterScaleChange = 30;   // ~0.5 s at ~60 fps; see ss_gui_on_timer
    // Redraw now: a rescale from the timer (window moved to another display) otherwise waited for
    // the next input event — the editor needed a click before it showed the new scale.
    gui->exporter->repaint();
}

#ifdef __APPLE__
constexpr const char* kWindowApi = CLAP_WINDOW_API_COCOA;
#else
constexpr const char* kWindowApi = CLAP_WINDOW_API_X11;
#endif

// The UI's idle (ss_gui_on_timer) runs on a host timer. Without idle, DPF never collects the file
// dialog's result (Load and Save do nothing) and the UI's own uiIdle() never runs. clap-wrapper's
// AUv2 host has no timers (its register_timer returns false), so on macOS the UI then runs its own
// on the main run loop, in the common modes so it keeps firing while a menu or sheet is up.
void startIdleTimer(GuiState* gui)
{
    if (gui->timerRegistered) return;
    const clap_host_t* host = ss_plugin_host(gui->plugin);
    const auto* timer = static_cast<const clap_host_timer_support_t*>(
        host->get_extension(host, CLAP_EXT_TIMER_SUPPORT));
    if (timer != nullptr && timer->register_timer(host, 16 /* ~60fps */, &gui->timerId)) {
        gui->timerRegistered = true;
        return;
    }
#ifdef __APPLE__
    if (gui->ownTimer != nullptr) return;
    CFRunLoopTimerContext context = { 0, gui, nullptr, nullptr, nullptr };
    gui->ownTimer = CFRunLoopTimerCreate(kCFAllocatorDefault, CFAbsoluteTimeGetCurrent() + 0.016, 0.016,
                                         0, 0,
                                         [](CFRunLoopTimerRef, void* info) {
                                             ss_gui_on_timer(static_cast<GuiState*>(info)->plugin, 0);
                                         },
                                         &context);
    if (gui->ownTimer != nullptr)
        CFRunLoopAddTimer(CFRunLoopGetMain(), gui->ownTimer, kCFRunLoopCommonModes);
#endif
}

void stopIdleTimer(GuiState* gui)
{
    if (gui->timerRegistered) {
        const clap_host_t* host = ss_plugin_host(gui->plugin);
        const auto* timer = static_cast<const clap_host_timer_support_t*>(
            host->get_extension(host, CLAP_EXT_TIMER_SUPPORT));
        if (timer != nullptr) timer->unregister_timer(host, gui->timerId);
        gui->timerRegistered = false;
    }
#ifdef __APPLE__
    if (gui->ownTimer != nullptr) {
        CFRunLoopTimerInvalidate(gui->ownTimer);
        CFRelease(gui->ownTimer);
        gui->ownTimer = nullptr;
    }
#endif
}

bool gui_is_api_supported(const clap_plugin_t*, const char* api, bool isFloating)
{
    return !isFloating && std::strcmp(api, kWindowApi) == 0;
}

bool gui_get_preferred_api(const clap_plugin_t*, const char** api, bool* isFloating)
{
    *api = kWindowApi;
    *isFloating = false;
    return true;
}

bool gui_create(const clap_plugin_t* plugin, const char* api, bool isFloating)
{
    if (!gui_is_api_supported(plugin, api, isFloating)) return false;
    auto* gui = new GuiState();
    gui->plugin = plugin;
    ss_plugin_set_gui(plugin, gui);   // plugin.cpp owns the pointer and hands it back to us
    return true;
}

void gui_destroy(const clap_plugin_t* plugin)
{
    auto* gui = static_cast<GuiState*>(ss_plugin_get_gui(plugin));
    ss_plugin_set_gui(plugin, nullptr);
    if (gui == nullptr) return;

    stopIdleTimer(gui);
    delete gui;   // the UIExporter is destroyed here, which tears the UI down
}

// The UIExporter's edit/set callbacks. `ptr` is whatever was passed as UIExporter's first argument —
// we pass the clap_plugin_t, so these forward straight into the seam.
void onEditParam(void* ptr, uint32_t index, bool started)
{
    const auto* plugin = static_cast<const clap_plugin_t*>(ptr);
    if (started) ss_param_begin_gesture(plugin, index);
    else         ss_param_end_gesture(plugin, index);
}

void onSetParam(void* ptr, uint32_t index, float value)
{
    ss_param_set_from_gui(static_cast<const clap_plugin_t*>(ptr), index, double(value));
}

bool gui_set_scale(const clap_plugin_t*, double) { return false; }   // logical size API (cocoa): no-op

bool gui_get_size(const clap_plugin_t* plugin, uint32_t* width, uint32_t* height)
{
    auto* gui = static_cast<GuiState*>(ss_plugin_get_gui(plugin));
    if (gui == nullptr) return false;
    // Host units, straight from the source of truth. Converting the UIExporter's pixel size back
    // with DPF's cached scale is what made the host allocate a container of the wrong size.
    *width  = gui->width;
    *height = gui->height;
    return true;
}

bool gui_can_resize(const clap_plugin_t*) { return true; }

bool gui_get_resize_hints(const clap_plugin_t*, clap_gui_resize_hints_t* hints)
{
    // The UI locks the 1080:780 design ratio via setGeometryConstraints(), so tell the host the same.
    hints->can_resize_horizontally = true;
    hints->can_resize_vertically   = true;
    hints->preserve_aspect_ratio   = true;
    hints->aspect_ratio_width      = DISTRHO_UI_DEFAULT_WIDTH;
    hints->aspect_ratio_height     = DISTRHO_UI_DEFAULT_HEIGHT;
    return true;
}

bool gui_adjust_size(const clap_plugin_t*, uint32_t*, uint32_t*) { return true; }   // accept as-is

bool gui_set_size(const clap_plugin_t* plugin, uint32_t width, uint32_t height)
{
    auto* gui = static_cast<GuiState*>(ss_plugin_get_gui(plugin));
    if (gui == nullptr) return false;
    gui->width  = width;
    gui->height = height;
    applySize(gui);
    return true;
}

bool gui_set_parent(const clap_plugin_t* plugin, const clap_window_t* window)
{
    auto* gui = static_cast<GuiState*>(ss_plugin_get_gui(plugin));
    if (gui == nullptr || std::strcmp(window->api, kWindowApi) != 0) return false;

    // cocoa is a void*, x11 is already an integer handle — hence the different casts.
#ifdef __APPLE__
    gui->parentWindow = reinterpret_cast<uintptr_t>(window->cocoa);
#else
    gui->parentWindow = static_cast<uintptr_t>(window->x11);
#endif

    if (!gui->exporter) {
        gui->exporter.reset(new UIExporter(
            const_cast<clap_plugin_t*>(plugin),   // callbacksPtr → the edit/set callbacks above
            gui->parentWindow,                    // winId: the host's embed target
            DEFAULT_SAMPLE_RATE,                  // the UI does not need the real rate
            onEditParam, onSetParam,
            nullptr, nullptr, nullptr, nullptr,   // state / note / size / file callbacks: unused
            nullptr,                              // bundlePath
            const_cast<clap_plugin_t*>(plugin),   // dspPtr → UI::getPluginInstancePointer()
            0.0,                                  // scaleFactor: 0 = auto
            // kTypeClassic, not kTypeAuto: matches DPF's own CLAP wrapper for this embedded case.
            DGL_NAMESPACE::Application::kTypeClassic));
        // The UIExporter starts at DISTRHO_UI_DEFAULT_WIDTH x HEIGHT *pixels*; put it at the host-unit
        // size instead, at the scale of the window it is actually in.
        applySize(gui);
    }
    // Here as well as in show(): clap-wrapper's AUv2 view never calls show() unless its local patch
    // (patches/clap-wrapper--auv2-gui-show.patch) is applied, and without idle Load / Save get no file.
    startIdleTimer(gui);
    return true;
}

bool gui_set_transient(const clap_plugin_t*, const clap_window_t*) { return false; }   // embedded only

void gui_suggest_title(const clap_plugin_t*, const char*) {}

bool gui_show(const clap_plugin_t* plugin)
{
    auto* gui = static_cast<GuiState*>(ss_plugin_get_gui(plugin));
    if (gui == nullptr || !gui->exporter) return false;

    startIdleTimer(gui);
    return true;
}

bool gui_hide(const clap_plugin_t* plugin)
{
    auto* gui = static_cast<GuiState*>(ss_plugin_get_gui(plugin));
    if (gui == nullptr || !gui->exporter) return false;

    stopIdleTimer(gui);
    return true;
}

const clap_plugin_gui_t kGui = {
    .is_api_supported  = gui_is_api_supported,
    .get_preferred_api = gui_get_preferred_api,
    .create            = gui_create,
    .destroy           = gui_destroy,
    .set_scale         = gui_set_scale,
    .get_size          = gui_get_size,
    .can_resize        = gui_can_resize,
    .get_resize_hints  = gui_get_resize_hints,
    .adjust_size       = gui_adjust_size,
    .set_size          = gui_set_size,
    .set_parent        = gui_set_parent,
    .set_transient     = gui_set_transient,
    .suggest_title     = gui_suggest_title,
    .show              = gui_show,
    .hide              = gui_hide,
};

} // namespace

extern "C" const clap_plugin_gui_t* ss_gui_extension(void) { return &kGui; }

// Host automation → an open editor. Called on the main thread by plugin.cpp.
extern "C" void ss_gui_push_param(void* guiPtr, uint32_t index, double value)
{
    auto* gui = static_cast<GuiState*>(guiPtr);
    if (gui != nullptr && gui->exporter)
        gui->exporter->parameterChanged(index, float(value));
}

// CLAP timer-support → pump the DPF/pugl event loop (see this file's header comment).
extern "C" void ss_gui_on_timer(const clap_plugin_t* plugin, clap_id)
{
    auto* gui = static_cast<GuiState*>(ss_plugin_get_gui(plugin));
    if (gui == nullptr || !gui->exporter) return;
    // The host window moved to a screen with a different backing scale (or the size was set before
    // it was in a window): re-derive the pixel size so drawing and mouse agree again.
    if (liveScale(gui) != gui->appliedScale) applySize(gui);
    // macOS defers drawing for a view whose window is being moved to another display, so the
    // repaint applySize() requested during the move may never reach the screen — the editor kept
    // its old look until a click redrew it. Keep asking for a short while so one repaint lands
    // after the move has settled. Ported from PolygraphModularUnified (acd7cec).
    if (gui->repaintTicksAfterScaleChange > 0) {
        --gui->repaintTicksAfterScaleChange;
        gui->exporter->repaint();
    }
    gui->exporter->plugin_idle();
}

END_NAMESPACE_DISTRHO
