/**
    bespoke synth, a software modular synthesizer
    Copyright (C) 2021 Ryan Challinor (contact: awwbees@gmail.com)

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
**/
//
//  SongCanvas.h
//  Bespoke
//
//  Module assembled by ArkyonVeil on April/24. Reheated in March/26-
//
//         ██
//         ▓▓
// █▓      ██      ▓█
//   ▒█▒        ▒█▒
//        █▯█
//        █▯█
//   ▒█▒        ▒█▒
// █▓      ██      ▓█
//         ▓▓
//         ██

#pragma once

#include "Transport.h"
#include "Checkbox.h"
#include "Canvas.h"
#include "CanvasScrollbar.h"
#include "CanvasTimeline.h"
#include "Slider.h"
#include "ClickButton.h"
#include "DropdownList.h"
#include "IAudioProcessor.h"
#include "SongCanvasNote.h"
#include "TextEntry.h"
#include "FlowGrid.h"
#include "SongCanvasRackElement.h"

#include <mutex>

#define SC_ANIMATE_SIN_VALUE ofGetGlobalTimeSeconds() * 12

class SongCanvasMixer;
class SongCanvasNote;
class SongCanvasNoteSampler;
class SongCanvasRackEnabler;
struct SongCanvasCrossfades;
class SongCanvasRackElement;
class SongCanvasAudioRackElement;
class Looper;
class SongCanvas;

//The "section" slider shows the names of the sections.
class SongCanvasSectionSlider : public IntSlider
{
public:
   SongCanvasSectionSlider(SongCanvas* songCanvas, int* var);
   std::string GetDisplayValue(float val) const override;

private:
   SongCanvas* mSongCanvas;
};

class SongCanvas : public IAudioSource,
                   public IDrawableModule,
                   public ICanvasListener,
                   public ITextEntryListener,
                   public IFloatSliderListener,
                   public IIntSliderListener,
                   public IButtonListener,
                   public IDropdownListener,
                   public IAudioPoller,
                   public IFlowGridListener,
                   public ITimeListener,
                   public ICanvasTimelineListener
{
public:
   SongCanvas();
   ~SongCanvas();

   //Init
   void CreateUIControls() override;
   void Init() override;
   void Exit() override;

   void SetEnabled(bool enabled) override { mEnabled = enabled; }
   bool IsEnabled() const override { return mEnabled; }
   void Resize(float w, float h) override;

   //Serialization
   void LoadLayout(const ofxJSONElement& moduleInfo) override;
   void SetUpFromSaveData() override;
   void SaveLayout(ofxJSONElement& moduleInfo) override;
   void SaveState(FileStreamOut& out) override;
   void LoadState(FileStreamIn& in, int rev) override;
   SongCanvasNote* ConvertLegacyElement(SongCanvasNote* element) const;
   int GetModuleSaveStateRev() const override { return 20; }

   //Input
   bool MouseMoved(float x, float y) override;
   void OnClicked(float x, float y, bool right) override;
   void MouseReleased() override;

   //Listeners
   void DropdownUpdated(DropdownList* list, int oldVal, double time) override;
   void CheckboxUpdated(Checkbox* checkbox, double time) override;
   void ButtonClicked(ClickButton* button, double time) override;
   void FloatSliderUpdated(FloatSlider* slider, float oldVal, double time) override;
   void IntSliderUpdated(IntSlider* slider, int oldVal, double time) override;
   std::string GetSectionLabel(int number) const; //Sections are numbered from 1.
   void TextEntryComplete(TextEntry* entry) override;
   void OnElementLoaded(FlowGridElement* element) override;
   void FeatureResize(int extraW, int extraH);
   int GetElementFactoryArgs() override;

   ofColor GetRowColor(int row) const { return mRowColors[row % mRowColors.size()]; };
   void ReloadMeasures(bool overrideAutoFit);
   void ProcessRackElementRightClickDropdown(DropdownList* list);
   void SetNewRackDropdownContext(SongCanvasRackElement* element);

   //Canvas
   void CanvasUpdated(Canvas* canvas) override;
   uint32_t GetNewCanvasElementId()
   {
      mCanvasElementIndex++;
      return mCanvasElementIndex;
   }
   void SetupCanvasElement(SongCanvasNote* element) const;
   void CanvasElementAdditionSuppressed(float posX, float posY) override;
   std::vector<SongCanvasNote*> GetAllCanvasElementsOfRack(const SongCanvasRackElement* element) const;
   std::vector<SongCanvasNote*> GetAllCanvasElementsOfLayer(int layerIndex) const;
   void UserUpdatedCanvasTimeline(float newLoopMin, float newLoopMax) override;
   void OnReset();
   int GetMeasureCount() const { return mMeasureCount; }
   bool IsLayerActive(int layerId) const { return layerId >= 0 && layerId < static_cast<int>(seqLayers.size()) && seqLayers[layerId].enabled; }
   bool IsCanvasElementActive(SongCanvasNote* element) const;
   void CanvasElementClicked(CanvasElement* element) override;
   bool CanvasPressed(Canvas* canvas, float x, float y) override;
   bool CanvasElementRightClicked(CanvasElement* element, float x, float y) override;
   float GetCanvasLengthInMeasures() const { return mCanvas->GetLength(); }
   void MarkCanvasDirty() { mPartCanvasDirty = true; }
   int GetLoadingRev() const { return mLoadingRev; }
   bool ShowsFadeHandles(const SongCanvasNote* note) const;
   void DrawClipFades(SongCanvasNote* clip, ofRectangle rect); //Draws the fades, handles and crossfades of a clip.
   //The overlaps of a sampler clip with others on its layer, which fade into one another.
   void GetCrossfades(const SongCanvasNoteSampler* clip, SongCanvasCrossfades& cross) const;

   //Timeline playback
   std::recursive_mutex& GetAudioStateMutex() const { return mAudioStateMutex; }
   void DrawClipLoopBar(SongCanvasNote* clip, const ofRectangle& rect) const;
   //Playhead position, in measures from the start of the canvas, for a sample of the current audio buffer.
   //Returns false if the playhead isn't moving.
   bool GetPlayheadMeasures(int sampleOffset, double& measures) const;
   //All canvas clips. Only use while holding the audio state mutex.
   const std::vector<SongCanvasNote*>& GetAudioNotes() const { return mAudioNotes; }

   //Racks
   void SetRackElementRenameState(SongCanvasRackElement* element, bool renaming);
   void AddNewRackPart(SongCanvasRackElement* element, bool autoSetup = true); //If autoSetup is false, skips some automated actions. Useful for loading.
   TextEntry* GetRackRenameTextbox() const { return mRackRenameTextBox; }
   void DeleteRackElement(SongCanvasRackElement* element);
   std::vector<SongCanvasRackElement*> GetAllRackElements() const; //These arrays are not cached, do not abuse.
   void OpenRightClickRackMenu(SongCanvasRackElement* element);
   SongCanvasRackElement* GetRackPartWithID(int id) const;
   SongCanvasRackElement* GetSelectedRackPart() const;
   float GetModuleMinWidth()
   {
      int xEndRackSpacing = 46;
      float base = MAX(300, 8 + mRackGrid->GetMinWidth() + xEndRackSpacing);
      if (mUserPreferredWidth > 0)
         return MAX(base, mUserPreferredWidth);
      return base;
   }
   float GetModuleMinHeight()
   {
      float base = 100 + seqLayers.size() * MinRowSize + mRackGrid->GetHeight() + mBottomOffsetSize - 16;
      //if (mUserPreferredHeight > 0)
      //   return MAX(base, mUserPreferredHeight);
      return base;
   }
   bool IsRackActive(SongCanvasRackElement* rackPart) const; //True if there's a part on the canvas with the same rack that is currently playing.
   void onFlowGridResize(float newBoundsX, float newBoundsY, float oldBoundsX, float oldBoundsY) override;
   void onFlowGridNewSelection(FlowGridElement* element) override;
   void onFlowGridSelectionCleared(FlowGridElement* element) override;
   int GetInternalRackId() const { return mInternalRackIDCounter; }
   void IncrementInternalRackId() { mInternalRackIDCounter++; } //TODO merge with GetInternalRackId()
   DropdownList* GetRackRightClickDropdown() const { return mRackElementRightClickDropdown; }
   SongCanvasRackElement* mRightClickDropdownElementContext{ nullptr };

   //Transport
   void OnTransportAdvanced(float amount) override;
   bool CheckNoteOverlap(SongCanvasNote* note, double relativeCanvasTime) const;
   void OnTimeEvent(double time) override;
   double GetEventTime(double lookAheadTime, double lookAheadPos, double eventPos) const;

   //Audio
   void Process(double time) override;
   SongCanvasMixer* GetMixer(int index);
   SongCanvasMixer* GetMixerRef(int index) const;
   void SortMixers(int reserveIndex = -1); //Sorts and cleans up unused mixers. Optionally reserves an empty mixer to prevent it from being cleaned up.
   float GetMixerSpaceAvailable() const { return kMixerPreferredWidth * mMixerDrawCompression; };
   float GetMixerCompression() const { return mMixerDrawCompression; }
   void Poll() override;

   //Animation
   float RescaleAnimationSpeedDelta() { return ofGetDeltaTime() * 96 * mDeltaAnimSpeedMultiplier; }
   void SetAnimationSpeedMultiplier(float mul) { mDeltaAnimSpeedMultiplier = mul; }
   void SetMixerOrphanTarget(IAudioReceiver* target, ofVec2f cableSourceCoord)
   {
      mMixerOrphanAudioTarget = target;
      mMixerOrphanSourceCoord = cableSourceCoord;
   }
   void SetMixerControlsState(bool active, int mixerIndex);
   SongCanvasMixer* GetSelectedMixer() const { return mMixerControlsSelected; }
   bool MixerControlsEnabled() { return mMixerControlsSelected != nullptr; };
   void SampleDropped(int x, int y, Sample* sample) override;
   void FilesDropped(std::vector<std::string> files, int x, int y) override;
   bool CanDropSample() const override { return true; }
   void SetMixerIdHighlight(int id) { mHighlightHintMixerId = id; }
   int GetMixerIdHighlight() { return mHighlightHintMixerId; }

   //Garbage Disposal
   void DisposeElement(IClickable* element);

   //IDrawable Misc
   int GetNumTargets() override { return 0; }
   void PostRepatch(PatchCableSource* cableSource, bool fromUserClick) override;
   static bool AcceptsAudio() { return false; }
   static bool AcceptsNotes() { return false; }
   static bool AcceptsPulses() { return false; }
   bool ShouldSuppressAutomaticOutputCable() override { return true; }
   bool IsResizable() const override { return true; }
   static IDrawableModule* Create() { return new SongCanvas(); }


   //Decoration
   enum EnumSongCanvasStyle
   {
      ESRed = 0,
      ESPink = 1,
      ESYellow = 2,
      ESCyan = 3,
      ESGreen = 4,
      ESOrange = 5,
      ESPurple = 6,
      ESBlue = 7,
      ESWhite = 8,
      ESBlack = 9,
      ESGlass = 10,
      ESCarbon = 11,
      ESCheckerboard = 12,
      ESTransport = 13,
      ESRGB = 14,
      ESPride = 15,
      ESTrans = 16
   };

   ofColor GetFancyStyleColour(EnumSongCanvasStyle style, float time);
   static std::array<ofColor, 2> ESCarbonColours;
   static std::array<ofColor, 3> ESRGBColours;
   static std::array<ofColor, 6> ESPrideColours;
   static std::array<ofColor, 4> ESTransColours;

   void RequestPostCanvasDrawCall(SongCanvasNote* note)
   {
      mPostCanvasDrawRequests.push_back(note);
   }

   //Part Public Configs
   enum class EnumSamplerAudioPreviewMode
   {
      TwoSecondsOrLess = 0,
      Never = 1,
      Always = 2,
   };
   EnumSamplerAudioPreviewMode mSamplerAudioPreviewMode = EnumSamplerAudioPreviewMode::TwoSecondsOrLess;

private:
   struct SongCanvasLayer
   {
      int baseColor;
      bool enabled;
      std::string layerName;
   };
   void UpdateEndMode();

   //IDrawableModule
   void DrawModule() override;
   void AddNewLayer(int index, SongCanvasLayer layer);
   void DeleteLayer(int index);
   void MoveLayerTo(int oldIndex, int newIndex);
   void ElementRemoved(CanvasElement* element) override;
   void ReloadHeader();


   Canvas* mCanvas{ nullptr };
   FloatSlider* mMeasureSlider{ nullptr };
   FloatSlider* mTransportSlider{ nullptr };
   std::vector<ofColor> mRowColors{};
   ClickButton* mResetButton{ nullptr };
   ClickButton* mPlayPauseButton{ nullptr };
   ClickButton* mSyncButton{ nullptr };
   CanvasScrollbar* mMainScrollbarHorizontal{ nullptr };
   DropdownList* mOnFinalMeasureDropdown{ nullptr };
   DropdownList* mCanvasIntervalDropdown{ nullptr };
   TextEntry* mRackRenameTextBox{ nullptr };
   std::string mRackRenameString;
   SongCanvasRackElement* mCurrentElementBeingRenamed{ nullptr };


   TextEntry* mMeasureBaseTextbox{ nullptr };
   TextEntry* mMeasureCountTextbox{ nullptr };
   TextEntry* mMeasureEndTextbox{ nullptr };

   Checkbox* mLocalModeCheckbox{ nullptr };

   TransportListenerInfo* mTransportListenerInfo{ nullptr };

   FlowGrid* mRackGrid{ nullptr };
   CanvasTimeline* mCanvasTimeline{ nullptr };

   static constexpr int MaxLayers = 101; //Further increasing this may cause crashes.
   float mTime{ 0 };
   float mLastTime{ 0 };
   double mCanvasRelativeTime{ 0 };
   bool mPartCanvasDirty{ false }; //If true, the Canvas will regenerate next tick.
   double mFlashRackStartTime{ 0 };

   bool mFlashRackEndTime{ false };

   int mStartCanvasXOffset{ 0 };
   static const int MinRowSize = 12;
   static const int StandardRowSize = 32;
   static const int mStandardMeasureSize = 48;
   static const int mDefaultMeasureSpawnAmount = 12;

   static const int mOffsetFromTopSpacing = 54; //old val 38, 44, 50
   static const int LayersListWidthSize = 162;
   static const int LayerMarginWidth = 12; //Free space left of the layer controls, so a layer can always be grabbed.
   static const int AdvancedConfigHSize = 100;
   static const int FlowGridRowHeightSize = 32;

   float mBottomOffsetSize{ 16 };
   float mBottomOffsetTarget{ 16 };
   bool mFlagResizeAnimationNeeded = false;

   float mUserPreferredWidth{ -1 };
   float mUserPreferredHeight{ -1 };

   bool mLocalMode{ false }; //If false, runs on local timing.
   int mMeasureStart{ 0 };
   int mMeasureCount{ 0 };
   int mMeasureEnd{ 0 }; //Secondary viewing style, translated internally to measure count.
   float mMeasureSize{ 0 };
   static constexpr float kMeasureSnapTolerance = .001f; //Absorbs rounding errors, in measures.
   bool mAutoScaleMeasureCount{ true }; //If true, automatically increases the amount of measures the panel holds.
   bool mLoopOnEnd{ false };
   bool mResetButtonAlsoStops{ false };
   bool mStartEndMeasureMode{ false };
   bool mReloadMeasureLoadFlag{ false };
   bool mLocalSynced{ true }; //Used in local mode's on end loop
   bool mLocalStopped{ false };
   bool mAlteredIntervalFlag{ false };
   bool mIsLoading{ false };

   bool mShowRealTime{ false };

   bool mPreviewRackSounds{ true }; //Sends a sound signal every time a rack part is interacted with.
   NoteInterval mCanvasInterval{ NoteInterval::kInterval_4n };
   int mCanvasIntervalInt{ NoteInterval::kInterval_4n };
   uint32_t mCanvasElementIndex{ 0 };

   ofVec2f mHeaderSplitter1;
   ofVec2f mHeaderSplitter2;

   int GetHeaderSingleRowMinSpace()
   {
      int val = 400 + (mShowRealTime ? 120 : 0) + (mLocalMode ? 0 : 100);
      return val;
   };

   int GetCanvasYOffset()
   {
      if (mWidth < GetHeaderSingleRowMinSpace())
         return mOffsetFromTopSpacing + 24;
      return mOffsetFromTopSpacing;
   }

   int GetRackGridStartYOffset()
   {
      return GetCanvasYOffset() + mCanvas->GetHeight() + 8;
   }

   int mInternalRackIDCounter{ 0 };
   int mExtraColumns;
   int mFlowGridRows{ 2 };
   int mPartNameCount{ 4 };

   int GetCanvasStartXOffset() const
   {
      if (expertPanelEnabled)
         return LayersListWidthSize + AdvancedConfigHSize;
      return LayersListWidthSize;
   }

   std::vector<SongCanvasNote*> mActiveElements{};

   std::array<TextEntry*, MaxLayers> mLayerNameTextbox = {};
   std::array<Checkbox*, MaxLayers> mLayerEnableCheckbox = {};
   std::array<ClickButton*, MaxLayers> mLayerSettingsButton = {};

   std::vector<SongCanvasLayer> seqLayers{};
   std::vector<SongCanvasLayer> layerBuffer{}; //The reason for this is clumsy <>3
   std::vector<SongCanvasNote*> mPostCanvasDrawRequests{};

   ClickButton* mRackAddNewButton{ nullptr };

   DropdownList* mRackAddNewDropdown{ nullptr };
   DropdownList* mRackElementRightClickDropdown{ nullptr };
   DropdownList* mLayerDropdownOptions{ nullptr };
   DropdownList* mClipPitchDropdown{ nullptr };

   //Enabler clips can choose the bar their loopers start on, by changing the looper offset while they play.
   struct ShiftedLooper
   {
      Looper* looper;
      float restoreOffset;
      float setOffset;
      float wantedOffset;
      bool wanted;
   };
   void UpdateLoopOffsets(double time);
   void ReleaseLoopOffsets(double time);
   void ResetLoopOffsetsAfterLoad(double time);
   void SetLooperOffset(Looper* looper, float offset, double time);
   float GetLooperOffset(Looper* looper) const;
   void GetClipLoopers(SongCanvasNote* clip, std::vector<Looper*>& loopers) const;
   //The clips that a choice in the menu of this one applies to.
   std::vector<SongCanvasNote*> GetClipBarClips(SongCanvasNote* clicked) const;
   void AddMuteOption(DropdownList* list, SongCanvasNote* clicked) const;
   void ToggleClipMute(SongCanvasNote* clicked);
   static constexpr int kMuteOption = 1000; //In the clip menus, apart from the pitches and bars.
   std::vector<ShiftedLooper> mShiftedLoopers;
   std::vector<Looper*> mLooperScratch; //Audio thread only.
   DropdownList* mClipBarDropdown{ nullptr };
   SongCanvasNote* mClipBarTarget{ nullptr };
   int mClipBarSelection{ 0 };

   //Sections: named markers on the measure bar. Guarded by the audio state mutex. See SongCanvasSections.cpp.
   struct SongCanvasSection
   {
      int bar; //In measures from the start of the canvas.
      std::string name;
   };
   enum SectionMenuOptions
   {
      kAddSection,
      kRenameSection,
      kDeleteSection,
   };
   void CreateSectionControls();
   void DrawSectionControls();
   void DrawSections(float canvasFoot);
   void PollSections();
   int GetSectionAt(double measure) const;
   int GetSectionEnd(int index) const;
   void UpdatePlaybackLoop(double playheadMeasure);
   void JumpToSection(int number);
   float GetResetMeasure() const; //Where reset goes, in measures from the start of the canvas.
   float GetMeasureX(double measure) const;
   ofRectangle GetSectionTagRect(int index) const;
   int GetSectionTagAt(float x, float y) const;
   bool SectionsClicked(float x, float y, bool right);
   void SectionMenuChosen();
   void OpenSectionNameEntry(int index);
   void CloseSectionNameEntry();
   void SectionNameEntered();
   void DragSection(float x);
   void ReleaseSection();
   void SaveSections(FileStreamOut& out);
   void LoadSections(FileStreamIn& in);
   std::vector<SongCanvasSection> mSections;
   SongCanvasSectionSlider* mSectionSlider{ nullptr };
   int mSectionNumber{ 0 };
   Checkbox* mLoopSectionCheckbox{ nullptr };
   bool mLoopSection{ false };
   DropdownList* mSectionDropdown{ nullptr };
   int mSectionMenuChoice{ -1 };
   int mSectionMenuTarget{ -1 };
   int mSectionMenuBar{ 0 };
   TextEntry* mSectionNameEntry{ nullptr };
   std::string mSectionName;
   int mRenamedSection{ -1 };
   int mDraggedSection{ -1 };
   bool mSectionDragged{ false };
   float mSectionPressX{ 0 };
   //What playback loops around, in measures from the start of the canvas.
   float mPlaybackLoopStart{ 0 };
   float mPlaybackLoopEnd{ 0 };
   bool mLoopingSection{ false };

   //Reordering layers by dragging their grip.
   int GetLayerAt(float y) const; //Closest layer to a height within the module.
   int GetGrabbableLayerAt(float x, float y) const; //The layer that pressing here would drag, or -1.
   void DrawLayerDragging();
   //Changing the fades of a sampler clip: the handles in its top corners set their length,
   //and the round ones on each fade can be moved to bend its curve. A crossfade has one round handle.
   enum class FadeHandle
   {
      Length,
      Shape,
      Crossfade
   };
   SongCanvasNote* GetFadeHandleAt(float x, float y, bool& isFadeIn, FadeHandle& handle) const;
   void DragFadeHandle(float x, float y);
   bool CanClipFade(const SongCanvasNote* clip) const; //Samplers always, enablers when they are connected to a value.
   double GetFadeUnitsPerMeasure(const SongCanvasNote* clip) const; //Fades are in seconds for samplers, and in measures otherwise.
   void UpdateFades(double time); //Fades what enablers are connected to.
   std::vector<SongCanvasRackEnabler*> mEnablers;
   SongCanvasNote* mFadeDragClip{ nullptr };
   bool mDraggingFadeIn{ true };
   FadeHandle mDraggingFadeHandle{ FadeHandle::Length };
   //Removing part of a selected clip by dragging across it while holding Ctrl (Command on macOS).
   static bool IsCutModifierHeld() { return GetKeyModifiers() == kModifier_Command; }
   bool IsOnResizeEdge(float x, float y) const; //Whether the canvas would resize a clip from here.
   SongCanvasNote* GetClipAt(float x, float y) const;
   double GetCanvasPositionAt(float x) const; //From 0 to 1 along the canvas.
   bool GetCutRange(double& from, double& to) const; //The part of the clip that is selected, snapped to the grid.
   void CutSelectedRange();
   void DrawCutSelection();
   SongCanvasNote* mCutClip{ nullptr };
   float mCutPressX{ 0 };
   float mCutDragX{ 0 };
   int mDraggedLayer{ -1 };
   int mLayerDropIndex{ -1 };
   int mHoveredLayer{ -1 };
   float mLayerDragY{ 0 };
   static constexpr float kLayerControlHeight = 15; //Used to centre the controls of a layer.
   int mClipPitchSelection{ 48 };
   SongCanvasNote* mClipPitchTarget{ nullptr };


   enum class RackElementRightClickBaseOptions
   {
      Nothing = 0,
      Rename = 1,
      Delete = 2,
      Enable = 3,
      Disable = 4,
   };
   int mRackElementRightClickIndex;

   enum RackAddNewElementOptions
   {
      enumEnabler = 0,
      enumPulser = 1,
      enumModulator = 2,
      enumSample = 3,
      enumKeyer = 4,
   };
   RackAddNewElementOptions mRackAddNewElementIndex;

   enum LayerDropDownOptions
   {
      enumLDPNothing,
      enumLDPAddNewLayerBelow,
      enumLDPDelete,
   };

   enum EnumOnEndMeasure
   {
      enumOEMContinue = 0,
      enumOEMLoop = 1,
      enumOEMStop = 2,
   };

   int mOnEndMeasure{ 0 };
   int mPreviousGlobalEndMeasure{ -1 };
   int mPreviousLocalEndMeasure{ -1 };

   EnumSongCanvasStyle mGlobalModeColor{ ESRed };
   EnumSongCanvasStyle mLocalModeColor{ ESPink };

   bool mMeasureSliderHovered{ false };
   IAudioReceiver* mMixerOrphanAudioTarget{ nullptr };
   LayerDropDownOptions mLayerDropDownOptions;
   int mLayerDropdownOptionButtonIndex;

   float mDeltaAnimSpeedMultiplier{ 1 };

   //Audio Handling
   float mMixerStartingXOffset{ 26 };
   SongCanvasMixer* mMixerControlsSelected{ nullptr };
   void UpdateSongCanvasMixerYSpacing();
   void ScheduleMixerDisposal(SongCanvasMixer* mixer);
   float const kMixerPreferredWidth{ 54 };
   float const kMixerControlsHeight{ 44 };
   float const kMixerControlsWidth{ 120 };
   float mMixerControlsYOffset{ 5 };
   float mMixerControlsDrawHeight{ 0 };
   float mMixerControlsDrawHeightTarget{ 0 };
   float mMixerControlsEdgeMin{ 8 };
   ofVec2f mMixerOrphanSourceCoord{ 0, 0 };
   float mSelectedMixerX; //Temp mixer cords, not updated if no mixer is selected.
   bool mScheduleMixerSort{ false };
   int mHighlightHintMixerId{ -1 };
   float mMixerDrawCompression{ 1.0f }; //0, width 0, 1
   double mLastMsPerBar = -1;
   int mLoadingRev{ 0 };
   std::vector<SongCanvasNote*> mAudioNotes{};
   SongCanvasNote* mLastClickedNote{ nullptr };
   double mLastClickedNoteTime = 0;

   bool mResetNextBuffer{ false };
   bool mSwitchOffEnablersAfterLoad{ false };
   bool mLoopQueued{ false };

   std::vector<SongCanvasMixer*> mMixers{};
   std::vector<SongCanvasAudioRackElement*> mAudioRacks{};

   mutable std::recursive_mutex mAudioStateMutex;

   //Need to destroy a multithreaded object, dump it here!
   std::vector<SongCanvasMixer*> mMixerDisposalQueue{};

   //Expert variables (Unused)
   bool expertPanelEnabled{ false };

   float debugTimeZeroTest = 999;
};
