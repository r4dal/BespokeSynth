//
// Created by ArkyonVeil on 13/03/2026.
//
#pragma once
#include "FlowGrid.h"
#include "PolyphonyMgr.h"
#include "Sample.h"
#include "SongCanvasMixer.h"

class SongCanvas;
class SongCanvasNote;
class SongCanvasMixer;
class SongCanvasRackSampler;
class PatchCableSource;
class FloatSlider;
class Looper;

class SongCanvasRackFactory : public FlowGridElementFactory
{
public:
   ~SongCanvasRackFactory() override = default;
   explicit SongCanvasRackFactory(SongCanvas* songCanvas)
   {
      mSongCanvas = songCanvas;
   }
   SongCanvas* mSongCanvas;
   FlowGridElement* Create(std::string typeName) override;
};

class SongCanvasRackElement : public FlowGridElement, public ITimeListener, public IButtonListener
{
public:
   SongCanvasRackElement(std::string partName, std::string internalName, SongCanvas* songCanvas);
   ~SongCanvasRackElement() override = default;

   void SetPartName(std::string newName);
   //The light of a playing rack part or clip, from 0 to 1. It takes as long to come on as to go off.
   static float StepPlayGlow(float glow, bool playing)
   {
      constexpr float kFadeSeconds = 0.15f;
      const float step = ofGetDeltaTime() / kFadeSeconds;
      return ofClamp(playing ? glow + step : glow - step, 0, 1);
   }
   void Excite(float excitePower)
   {
      mPendingFlash = true;
      if (mExcitePower < excitePower)
         mExcitePower = excitePower;
   } //Make it dance
   void SetExciteWiggle(float excitePower) { mExciteWiggle = excitePower; } //Make it do a base level of dancing, handy for long events.
   void SetExciteConstant(float excitePower) { mExciteConstant = excitePower; }
   float GetExciteValue() const { return mExcitePower; };

   void CreateUIControls() override;
   void UpdatePartNameData();
   virtual void OnEnter(SongCanvasNote* element, double time) = 0;
   virtual void OnProcessTransport(){};
   virtual void OnExit(SongCanvasNote* element, double time) = 0;
   float GetPreferredWidth() const override;
   virtual void HandleRightClickDropdown(int optionValue){};
   virtual std::vector<DropdownListElement> GetRightClickOptions() { return {}; };
   virtual int GetHighlightedRightClickOption() const { return -1; } //Shown in yellow, -1 for none.
   virtual void DrawRackGraphics() = 0;
   virtual bool NoteOverlapSustain() { return false; } //If overlapping/next to another of the same rack, skip on-exit


   void SaveState(FileStreamOut& out) override;
   void LoadState(FileStreamIn& in, int rev) override;
   virtual void OnLoadFinish(){}; //Runs after the Song Canvas is fully initialized. Normally this shouldn't be needed, but Ark -> Idiot

   //Canvas stuff
   virtual void DrawCanvasNoteGraphics(SongCanvasNote* element, ofRectangle rect){};
   virtual void SetupCanvasPart(SongCanvasNote* element){};
   virtual void DeletedCanvasPart(SongCanvasNote* element){};
   virtual float GetNotePosQuantizationOverride(SongCanvasNote* element, float input, int context) { return -1; }
   virtual float ConstrainNoteResize(SongCanvasNote* element, float input, bool isStartEdge); //Keeps clips from getting shorter than a 64th.


   std::string* GetName() { return mElementName; }
   void SetRenameState(bool newState) { mRenameActive = newState; }
   void OnTimeEvent(double time) override{};
   void OnClicked(float x, float y, bool right) override;
   bool MouseMoved(float x, float y) override;
   void MouseReleased() override;
   void ButtonClicked(ClickButton* button, double time) override{};
   float GetCenteredElementY(IUIControl* element) const { return (mHeight - element->GetRect(true).height) / 2; }
   float GetCompression() const { return MIN(1, mWidth / GetPreferredWidth()); } //Returns the current scale, in comparison to the preferred size. 1->no comp. 0.5->half comp. 0->infinite comp
   virtual ofVec2f GetOutputPos() const { return { mWidth - GetReservedRightWidth() / 2, mHeight / 2 }; }
   virtual void OnTempoUpdated(){};

   bool IsRackEnabled() const { return mRackEnabled; }
   virtual void SetRackEnabled(bool enabled) { mRackEnabled = enabled; }

   virtual int GetRackNoteFactoryArgs() { return 0; }
   virtual void SongCanvasOptionsUpdated(){};

   int mInternalRackID;

protected:
   void DrawModule() override; //Reserved for base graphics.

   virtual void DrawExtendedBaseGraphics(){};

   virtual float GetMinTextSpace() const { return 55; } //Minimum space to reserve for text.
   float const kMaxTextSize{ 200 }; //How much room part name text can occupy before we truncate the excess.
   float const kLeftWidthPadding{ 8 }; //Padding from left of rack to text
   float const kPartNameToContentPadding{ 8 }; //Padding from text to content.
   float const kGenericCableOutSpace{ 32 }; //Pixels reserved for outputs (usually cables). At right of panel.
   float const kPartNameFontSize{ 12 };

   //Constants, for PreferredWidth Calculations
   //You're strongly discouraged from using these anywhere but GetPreferredWidth() checks.
   virtual float GetReservedPrefLeftWidth() const; //Reserved space for part name, plus padding.
   virtual float GetReservedPrefRightWidth() const { return kGenericCableOutSpace; }; //Generally the same but some base rack types may alter this.

   //Dynamic, affected by compression and draw accurate.
   virtual float GetReservedLeftWidth() const { return GetReservedPrefLeftWidth() * GetCompression(); } //Affected by compression. Should place unique stuff after this.
   virtual float GetReservedRightWidth() const { return GetReservedPrefRightWidth() * GetCompression(); } //Affected by compression. Typically used for rack outputs.
   float GetLeftReservedToTextEnd() const;

   SongCanvas* mSongCanvas;
   std::string* mElementName; //The true name of the rack.
   std::string mDisplayPartName; //The displayed name of the rack.

   //Canvas part colours here for consistency and ease of comparison.
   const ofColor mCanvasPulserColor = ofColor(180, 180, 0);
   const ofColor mCanvasLFOColor = ofColor::purple;
   const ofColor mCanvasSamplerColor = ofColor(40, 180, 40);
   const ofColor mCanvasSamplerColor2 = ofColor(20, 70, 20);
   const ofColor mCanvasOnePulseColor = ofColor(80, 80, 0);

   TextTruncationSettings mPartNameTruncationSettings;

private:
   float GetRenameSpaceUsed() const;
   bool mRenameActive{ false };
   bool mRackEnabled{ true };
   float mExcitePower{ 0 };
   float mExciteWiggle{ 0 };
   float mExciteDrag{ 0 };
   float mExciteConstant{ 0 };
   float mPlayGlow{ 0 };
   bool mPendingFlash{ false }; //Something started playing since the last draw.
   double mLastClickTime{ 0 };
   float mLastRenameSize{ -1 };

   float mRackNameStringPreferredWidth{ 0 };
   bool mBufferQuickRename = false;

   int mDebugClick{ 0 };
   TextEntry* mElementRenameTextBox;
};

//Rack elements that produce sound should inherit this for consistent support and convenience methods such as channel assigment.
class SongCanvasAudioRackElement : public SongCanvasRackElement, public IAudioSource, public ITextEntryListener
{
public:
   SongCanvasAudioRackElement(const std::string& partName, const std::string& internalName, SongCanvas* songCanvas)
   : SongCanvasRackElement(partName, internalName, songCanvas)
   {}
   ~SongCanvasAudioRackElement();

   SongCanvasMixer* GetMixer() const { return mMixer; };
   ChannelBuffer* GetMixerBuffer() const { return mMixerBuffer; };
   int GetMixerIndex() { return mMixerIndex; }
   void CreateUIControls() override;
   void SetMixer(SongCanvasMixer* mixer);
   void TextEntryComplete(TextEntry* entry) override;

   int GetNumTargets() override { return 0; };
   bool ShouldSuppressAutomaticOutputCable() override { return true; };
   void OnPostResize() override;
   bool MouseMoved(float x, float y) override;

   void SaveState(FileStreamOut& out) override;
   void LoadState(FileStreamIn& in, int rev) override;

protected:
   void SwapMixers(int newIndex);
   float GetReservedPrefRightWidth() const override { return 34; };
   int mMixerIndex{ -1 };

private:
   void DrawExtendedBaseGraphics() override;
   SongCanvasMixer* mMixer;
   ChannelBuffer* mMixerBuffer;
   TextEntry* mChannelPicker;
   bool mLoading{ false };
};

/////////////
///Enabler///
/////////////

class SongCanvasRackEnabler : public SongCanvasRackElement
{
public:
   SongCanvasRackEnabler(const std::string& partName, SongCanvas* owner);
   ~SongCanvasRackEnabler();
   std::string GetFlowGridElementType() const override { return "partenabler"; };
   void CreateUIControls() override;
   static IDrawableModule* Create() { return new SongCanvasRackEnabler("Part", nullptr); };
   bool mEnablerInverted{ false };
   void OnEnter(SongCanvasNote* element, double time) override;
   void OnExit(SongCanvasNote* element, double time) override;
   bool Drives(const IUIControl* control) const; //Whether the on/off output is connected to it.
   void DrawRackGraphics() override;
   void OnPostResize() override;
   bool NoteOverlapSustain() override { return true; };

   void SetupCanvasPart(SongCanvasNote* element) override;
   void DrawCanvasNoteGraphics(SongCanvasNote* element, ofRectangle rect) override;

   void HandleRightClickDropdown(int optionValue) override;
   std::vector<DropdownListElement> GetRightClickOptions() override;
   void SaveState(FileStreamOut& out) override;
   void LoadState(FileStreamIn& in, int rev) override;
   int GetModuleSaveStateRev() const override { return 3; }
   void PostRepatch(PatchCableSource* cableSource, bool fromUserClick) override;

   //The optional second cable goes to a value, such as a volume, that the fades of the clips change.
   //While a clip is fading, the value is ramped, and afterwards it is put back to where it was.
   //Callers hold the audio state mutex.
   bool CanFade() const { return !mEnablerInverted && GetFadeSlider() != nullptr; }
   void UpdateFade(float level, double time); //From 0 to 1, where 1 leaves the value alone.
   void ReleaseFade(double time);
   bool HasPendingFadeRestore() const { return mFadePendingRestore; }
   void ApplyPendingFadeRestore(double time); //For a patch saved in the middle of a fade.

   static constexpr int kNumColors = 15;
   void SetColorIndex(int index);
   void AssignUnusedColor(); //Picks the palette colour used by the fewest other enablers.
   //The loopers switched or changed by the on/off output, directly or through group controls.
   void GetLoopers(std::vector<Looper*>& loopers) const;

   bool HasDarkColor() const;
   bool HasLightColor() const;
   int GetHighlightedRightClickOption() const override;


private:
   void ApplyRackColor();
   void RefreshCanvasParts();
   ofColor GetPaletteColor() const;
   ofColor GetCableColor() const;

   FloatSlider* GetFadeSlider() const;

   PatchCableSource* mEnablerCable{ nullptr };
   int mColorIndex{ -1 };
   PatchCableSource* mFadeCable{ nullptr };
   FloatSlider* mFadedSlider{ nullptr }; //Set while its value is being faded.
   float mFadeRestoreValue{ 0 };
   float mFadeLastValue{ 0 }; //What the fade last set, to notice when something else changes the value.
   bool mFadePendingRestore{ false };
};

/////////////
///Pulser///
/////////////

class SongCanvasRackPulser : public SongCanvasRackElement, public IDropdownListener
{
public:
   SongCanvasRackPulser(const std::string& partName, SongCanvas* songCanvas);
   ~SongCanvasRackPulser();
   std::string GetFlowGridElementType() const override { return "partpulser"; };
   void OnEnter(SongCanvasNote* element, double time) override;
   void OnExit(SongCanvasNote* element, double time) override;
   void OnTimeEvent(double time) override;
   void DrawRackGraphics() override;
   void CreateUIControls() override;
   void Init() override;
   void OnPostResize() override;
   static IDrawableModule* Create() { return new SongCanvasRackPulser("Part", nullptr); };
   PatchCableSource* mPulserCable;
   NoteInterval GetInterval() { return mPulserInterval; }
   float GetPreferredWidth() const override;
   void SetInterval(NoteInterval interval) { mPulserInterval = interval; }

   void SetupCanvasPart(SongCanvasNote* element) override;
   void DrawCanvasNoteGraphics(SongCanvasNote* element, ofRectangle rect) override;

   bool mOnePulseMode{ false };
   void HandleRightClickDropdown(int optionValue) override;
   std::vector<DropdownListElement> GetRightClickOptions() override;
   void DropdownUpdated(DropdownList* list, int oldVal, double time) override;
   void UpdateMode();
   void SaveState(FileStreamOut& out) override;
   void LoadState(FileStreamIn& in, int rev) override;

protected:
   float GetMinTextSpace() const override
   {
      if (mOnePulseMode)
         return 55;
      return 45;
   }

private:
   DropdownList* mIntervalSelector{ nullptr };
   NoteInterval mPulserInterval = kInterval_8n;
   TransportListenerInfo* mTransportListenerInfo{ nullptr };
};

////////////////////////
///MODULATOR ENVELOPE///
////////////////////////

class SongCanvasRackModEnvelope : public SongCanvasRackElement
{
public:
   std::string GetFlowGridElementType() const override { return "partmodenvelope"; };
   static IDrawableModule* Create() { return new SongCanvasRackModEnvelope("Part", nullptr); }
   SongCanvasRackModEnvelope(const std::string& partName, SongCanvas* songCanvas);
   void OnEnter(SongCanvasNote* element, double time) override{};
   void OnExit(SongCanvasNote* element, double time) override{};

   void SetupCanvasPart(SongCanvasNote* element) override;

   void DrawRackGraphics() override{};
   void SaveState(FileStreamOut& out) override;
   void LoadState(FileStreamIn& in, int rev) override;
};

/////////////////////
///MODULATOR CURVE///
/////////////////////


///////////
///Keyer///
///////////

//Unimplemented, see note in SongCanvasRackElement.cpp

class SongCanvasRackKeyer : public SongCanvasRackElement
{
public:
   SongCanvasRackKeyer(const std::string& partName, SongCanvas* songCanvas);
   std::string GetFlowGridElementType() const override { return "partkeyer"; }
   float GetPreferredWidth() const override { return 90; }
   static IDrawableModule* Create() { return new SongCanvasRackKeyer("Part", nullptr); };

private:
   PatchCableSource* mKeyerCable{ nullptr };
   void OnEnter(SongCanvasNote* element, double time) override{};
   void OnExit(SongCanvasNote* element, double time) override{};
   void DrawRackGraphics() override;
   void SaveState(FileStreamOut& out) override;
   void LoadState(FileStreamIn& in, int rev) override;
};
