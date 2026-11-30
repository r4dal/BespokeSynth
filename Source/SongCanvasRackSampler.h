//
// Created by ArkyonVeil on 14/04/2026.
//


/////////////
///Sampler///
/////////////
#pragma once
#include "ADSRDisplay.h"
#include "SampleVoice.h"
#include "SongCanvasRackElement.h"


class SongCanvasNoteSampler;
class SongCanvasRackSampler : public SongCanvasAudioRackElement, public IFloatSliderListener, public IIntSliderListener
{
public:
   SongCanvasRackSampler(const std::string& partName, SongCanvas* songCanvas);
   ~SongCanvasRackSampler();
   void KillAudio(); //Stops previews.
   void ClearStreams(); //Stops all audio immediately.
   std::string GetFlowGridElementType() const override { return "partsampler"; };
   void CreateUIControls() override;
   static IDrawableModule* Create() { return new SongCanvasRackSampler("Part", nullptr); };
   void OnEnter(SongCanvasNote* element, double time) override;
   void OnExit(SongCanvasNote* element, double time) override;
   void LoadFileSample();
   static Sample* ReadSampleFile(const std::string& path); //Null if the file can't be played.
   void ReleaseSample(); //Frees the sample of a removed rack element.
   void ApplyClipLength(SongCanvasNoteSampler* element); //Sizes a clip from its duration at the current tempo.
   //Repitches a clip like a record: it covers the same audio, so its length changes with the speed.
   void SetClipPitch(SongCanvasNoteSampler* element, int pitch);
   float GetPreferredWidth() const override;
   void ButtonClicked(ClickButton* button, double time) override;
   bool MouseMoved(float x, float y) override;
   void SetSample(Sample* sample);
   void PlaySample(int notePitch = 48); //Preview, independent of the timeline.
   void OnPostResize() override;
   void OnClicked(float x, float y, bool right) override;
   void SongCanvasOptionsUpdated() override;
   bool TestIntercepts(float x, float y, bool right) override;
   void FilesDropped(std::vector<std::string> files, int x, int y) override;
   void DrawFades(SongCanvasNoteSampler* clip, ofRectangle rect);
   void SampleDropped(int x, int y, Sample* sample) override;
   bool CanDropSample() const override { return true; }
   bool CanBeHeard() const { return mSample != nullptr && IsRackEnabled(); }

   int GetModuleSaveStateRev() const override { return 1; };

   std::vector<DropdownListElement> GetRightClickOptions() override;
   void HandleRightClickDropdown(int optionValue) override;
   void ReloadAudioOptions();

   ChannelBuffer* GetBuffer() { return &mWriteBuffer; }
   int GetActiveOptions() const { return mVolumeEnabled + mADSREnabled; }

   //Canvas Stuff
   void SetupCanvasPart(SongCanvasNote* element) override;
   void DrawCanvasNoteGraphics(SongCanvasNote* element, ofRectangle rect) override;
   float ConstrainNoteResize(SongCanvasNote* element, float input, bool isStartEdge) override;
   int GetRackNoteFactoryArgs() override { return 1; };

   void OnTempoUpdated() override;

   void SaveState(FileStreamOut& out) override;
   void LoadState(FileStreamIn& in, int rev) override;
   void OnLoadFinish() override;
   void Process(double time) override;
   void DrawRackGraphics() override;
   void SetRackEnabled(bool enabled) override;

   void FloatSliderUpdated(FloatSlider* slider, float oldVal, double time) override { mMemVolume = slider->GetValue(); };
   void IntSliderUpdated(IntSlider* slider, int oldVal, double time) override{};

   DrawAudioBufferSettings mDrawAudioBufferSettings;

   struct RackSampleButton
   {
      RackSampleButton(SongCanvasRackSampler* owner);
      void OnMouseMove(float x, float y);
      bool CheckIntercept(float x, float y);
      void OnClick(float x, float y, bool right);
      void Draw();
      void UpdateRect();
      void SetRect(float x, float y, float width, float height);

      bool mHoveredTotal{ false };
      bool mHoveredPlay{ false };
      bool mHoveredStop{ false };
      bool mHoveredName{ false };
      bool mHoveredDrag{ false };
      bool mDrawControlOptions{ false };
      Sample* mSample{ nullptr };
      ofRectangle mRect;
      ofRectangle mPlayButtonRect;
      ofRectangle mStopButtonRect;
      ofRectangle mDragButtonRect;
      SongCanvasRackSampler* mOwner;
      DrawAudioBufferSettings mDrawAudioBufferSettings;
      TextTruncationSettings mSampleRenderNameSettings;
      std::string mDisplayName;
      std::string mFullSampleName;

      const float kMinWidthDrawButtons = 45;
      float mNameDisplayAnimOffset;
      float mFullNameWidth;
   };
   RackSampleButton mSampleButton;

protected:
   float GetMinTextSpace() const override { return 35; }

private:
   //One clip being read from the sample, following the playhead.
   struct ClipStream
   {
      const SongCanvasNote* mNote{ nullptr }; //Only used as an identifier once released.
      bool mActive{ false };
      bool mReleasing{ false };
      bool mPreview{ false };
      bool mUseEnvelope{ false };
      bool mEnvelopeRelease{ false }; //Released at the end of its clip, so the envelope tail plays out.
      double mPos{ 0 }; //In file samples.
      double mStep{ 1 };
      double mOffset{ 0 }; //Difference from the playhead position, introduced by tempo changes.
      float mGain{ 0 };
      float mFade{ 1 }; //Level of the clip's fades. Kept once released.
      ::ADSR mEnvelope;
   };
   static constexpr int kMaxClipStreams = 32;
   static constexpr int kMaxClipsPerBuffer = 64;

   void ProcessClips(double time, int bufferSize);
   ClipStream* FindStream(const SongCanvasNote* note);
   ClipStream* AllocateStream();
   void ReleaseStream(ClipStream& stream, double time, bool atClipEnd);
   void RenderStream(ClipStream& stream, double time, int bufferPos, float volume);

   std::array<ClipStream, kMaxClipStreams> mStreams{};
   double mStreamMsPerBar{ -1 };

   Sample* mSample{ nullptr };
   bool mLongSample{ false };
   bool mSCLoadingDone{ true };

   bool mExpandProperties{ true };
   bool mExpandPropertiesButtonHovered{ false };

   bool mVolumeEnabled{ false };
   bool mADSREnabled{ false };

   FloatSlider* mVolumeSlider{ nullptr };
   ADSRDisplay* mADSRDisplay{ nullptr };

   ofColor const kOptionNameColour{ 101, 198, 101, 255 };

   float mMemVolume{ 0.5f };
   ADSR mMemADSR;

   float const kSamplerButtonWidthPref{ 76 };
   float const kSliderWidthPref{ 40 };
   float const kADSRWidthPref{ 45 };
   float const kOptionsPadding{ 4 };
   float const kExpandPropertiesButtonWidthPref{ 10 };

   float mExpandPropertiesWidth{ 0 };
   ofVec2f mExpandPropertiesTrianglePos{ 0, 0 };
   ChannelBuffer mWriteBuffer;
   SampleVoiceParams mVoiceParams{};
   float mSampleDisplayNameWidth{ 0 };
   const float mSampleDisplayNameWidthDefault{ 55 };
};

//Where a sampler clip overlaps others on its layer.
struct SongCanvasCrossfades
{
   double mIn{ 0 }; //Length of the overlap at the start of the clip, in measures. 0 if none.
   double mOut{ 0 }; //And at its end.
   //The point where the two curves of each crossfade cross, see SongCanvasNoteSampler::mCrossPoint.
   double mInPoint{ .5 };
   double mInShape{ 0 };
   double mOutPoint{ .5 };
   double mOutShape{ 0 };
   SongCanvasNoteSampler* mInClip{ nullptr }; //The clip faded out of at the start.
   SongCanvasNoteSampler* mOutClip{ nullptr }; //The clip faded into at the end, which holds that crossfade's point.
};

class SongCanvasNoteSampler : public SongCanvasNote
{
public:
   using SongCanvasNote::SongCanvasNote; //Inherit the constructors. Nothing else needed here.
   void SaveState(FileStreamOut& out) override;
   void LoadState(FileStreamIn& in) override;

   CanvasElement* CreateDuplicate() const override;

   double GetPlaybackRate() const { return std::exp2((mPitch - 48) / 12.0); }

   int mPitch{ 48 };
   double mTrimStart{ 0 }; //Seconds of the file skipped before the clip starts.
   double mDuration{ -1 }; //Length of the clip in seconds of playback. Negative until a sample is available.

   //Fades at both ends of the clip, in seconds of playback.
   double mFadeIn{ 0 };
   double mFadeOut{ 0 };
   //The curve of each fade passes through one point: how far from the silent end it is, and the level there.
   //Both run from 0 to 1, and equal values give a straight line.
   double mFadeInPoint{ .5 };
   double mFadeInShape{ .5 };
   double mFadeOutPoint{ .5 };
   double mFadeOutShape{ .5 };
   static constexpr double kMinFadePoint = .08;
   static constexpr double kMaxFadePoint = .92;
   static constexpr float kMinWidthForShape = 16; //Narrower fades have no handle to bend them.
   //The level of a fade curve, from 0 to 1, for how far through the fade it is.
   static double ShapeFade(double progress, double point, double shape);
   //Overlapping clips fade into one another. Their two curves cross at a point which can be moved: how far
   //through the overlap, and at what level. It belongs to the clip that starts later.
   //The default keeps the combined loudness steady.
   static constexpr double kDefaultCrossShape = .7071;
   double mCrossPoint{ .5 };
   double mCrossShape{ kDefaultCrossShape };
   //The level of one side of a crossfade, for how far it is from its silent end.
   static double CrossfadeCurve(double progress, double point, double shape);
   static constexpr float kMinWidthForFades = 24; //Narrower clips have no fade handles.
   static constexpr float kFadeHandleSize = 6;
   //The fades as applied: they can't overlap, or be longer than a clip that has since been shortened.
   void GetFades(double clipSeconds, double& fadeIn, double& fadeOut) const;
   //From 0 to 1, for a position in seconds from the start of the clip.
   //A crossfade replaces the clip's own fade at that end. Its lengths are given in seconds here.
   float GetFadeLevel(double position, double clipSeconds, const SongCanvasCrossfades& cross) const;
};