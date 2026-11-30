//
// Created by ArkyonVeil on 14/04/2026.
//

#include "SongCanvasRackSampler.h"

#include "INoteReceiver.h"
#include "ModularSynth.h"
#include "juce_audio_formats/juce_audio_formats.h"
using namespace juce;

SongCanvasRackSampler::SongCanvasRackSampler(const std::string& partName, SongCanvas* songCanvas)
: SongCanvasAudioRackElement(partName, GetFlowGridElementType(), songCanvas)
, mWriteBuffer(gBufferSize)
, mSampleButton(this)
{
   SetColor(ofColor::green);
   mVoiceParams.mVol = mMemVolume;
   mVoiceParams.mAdsr.Set(10, 0, 1, 10);
   mMemADSR = mVoiceParams.mAdsr;

   mSampleDisplayNameWidth = mSampleDisplayNameWidthDefault;
   mDrawAudioBufferSettings.maxChannels = 1;
}
SongCanvasRackSampler::~SongCanvasRackSampler()
{
   delete mSample;
}

void SongCanvasRackSampler::KillAudio()
{
   std::unique_lock<std::recursive_mutex> lock;
   if (mSongCanvas)
      lock = std::unique_lock<std::recursive_mutex>(mSongCanvas->GetAudioStateMutex());
   for (auto& stream : mStreams)
   {
      if (stream.mPreview)
         stream.mReleasing = true;
   }
}
void SongCanvasRackSampler::CreateUIControls()
{
   SongCanvasAudioRackElement::CreateUIControls();
   mVolumeSlider = new FloatSlider(this, "volume", 0, mHeight + 2, 30, 15, &mVoiceParams.mVol, 0, 2, 2);
   mVolumeSlider->SetShowName(false);
   mVolumeSlider->SetShowing(false);
   mVolumeSlider->SetHoldCableWhileHidden(true);

   mADSRDisplay = new ADSRDisplay(this, "ADSR", 3, mHeight + 2, 80, 50, &mVoiceParams.mAdsr);
   mADSRDisplay->SetShowing(false);
   mADSRDisplay->SetHoldCableWhileHidden(true);
}

void SongCanvasRackSampler::OnEnter(SongCanvasNote* element, double time)
{
   //Audio follows the playhead in ProcessClips(), this is only visual feedback.
   if (mSample && !mSample->IsSampleLoading())
      Excite(1);
}
void SongCanvasRackSampler::OnExit(SongCanvasNote* element, double time)
{
}

void SongCanvasRackSampler::ApplyClipLength(SongCanvasNoteSampler* element)
{
   if (!element || !mSample || mSample->LengthInSamples() <= 0)
      return;

   const double fileLength = mSample->LengthInSeconds();
   const double rate = element->GetPlaybackRate();
   element->mTrimStart = std::clamp(element->mTrimStart, 0.0, fileLength);
   if (element->mDuration < 0)
      element->mDuration = (fileLength - element->mTrimStart) / rate;

   const double secondsPerCanvas = mSongCanvas->GetCanvasLengthInMeasures() * TheTransport->MsPerBar() / 1000;
   if (secondsPerCanvas > 0)
      element->SetEnd(element->GetStart() + element->mDuration / secondsPerCanvas);
}

void SongCanvasRackSampler::SetClipPitch(SongCanvasNoteSampler* element, int pitch)
{
   std::lock_guard<std::recursive_mutex> lock(mSongCanvas->GetAudioStateMutex());
   const double oldRate = element->GetPlaybackRate();
   element->mPitch = pitch;
   if (element->mDuration >= 0)
      element->mDuration *= oldRate / element->GetPlaybackRate();
   ApplyClipLength(element);
   mSongCanvas->MarkCanvasDirty();
}

float SongCanvasRackSampler::ConstrainNoteResize(SongCanvasNote* element, float input, bool isStartEdge)
{
   auto* clip = dynamic_cast<SongCanvasNoteSampler*>(element);
   const double secondsPerCanvas = mSongCanvas->GetCanvasLengthInMeasures() * TheTransport->MsPerBar() / 1000;
   if (!clip || !mSample || mSample->LengthInSamples() <= 0 || secondsPerCanvas <= 0)
      return SongCanvasRackElement::ConstrainNoteResize(element, input, isStartEdge);

   const double kMinClipSeconds = .01;
   const double rate = clip->GetPlaybackRate();
   const double start = clip->GetStart();
   const double end = clip->GetEnd();

   if (isStartEdge)
   {
      //Trims the front of the clip. The audio stays where it is on the timeline.
      const double earliest = start - clip->mTrimStart / rate / secondsPerCanvas;
      const double latest = end - kMinClipSeconds / secondsPerCanvas;
      const double newStart = MAX(earliest, MIN(latest, (double)input));
      const double deltaSeconds = (newStart - start) * secondsPerCanvas;
      clip->mTrimStart = MAX(0.0, clip->mTrimStart + deltaSeconds * rate);
      clip->mDuration = (end - newStart) * secondsPerCanvas;
      return newStart;
   }

   //Trims or extends the back of the clip, up to the end of the file.
   const double shortest = start + kMinClipSeconds / secondsPerCanvas;
   const double longest = start + (mSample->LengthInSeconds() - clip->mTrimStart) / rate / secondsPerCanvas;
   const double newEnd = MIN(longest, MAX(shortest, (double)input));
   clip->mDuration = (newEnd - start) * secondsPerCanvas;
   return newEnd;
}

void SongCanvasRackSampler::LoadFileSample()
{
   auto file_pattern = TheSynth->GetAudioFormatManager().getWildcardForAllFormats();
   if (File::areFileNamesCaseSensitive())
      file_pattern += ";" + file_pattern.toUpperCase();
   FileChooser chooser("Load sample", File(ofToSamplePath("")),
                       file_pattern, true, false, TheSynth->GetFileChooserParent());
   if (chooser.browseForFileToOpen())
   {
      auto file = chooser.getResult();

      if (auto* sample = ReadSampleFile(file.getFullPathName().toStdString()))
         SetSample(sample);
   }
}

Sample* SongCanvasRackSampler::ReadSampleFile(const std::string& path)
{
   auto sample = std::make_unique<Sample>();
   if (!sample->Read(path.c_str()) || sample->LengthInSamples() <= 0)
      return nullptr;
   return sample.release();
}

void SongCanvasRackSampler::ReleaseSample()
{
   std::lock_guard<std::recursive_mutex> lock(mSongCanvas->GetAudioStateMutex());
   ClearStreams();
   delete mSample;
   mSample = nullptr;
   mSampleButton.mSample = nullptr;
}


void SongCanvasRackSampler::ButtonClicked(ClickButton* button, double time)
{
}
bool SongCanvasRackSampler::MouseMoved(float x, float y)
{
   bool r = SongCanvasAudioRackElement::MouseMoved(x, y);
   mSampleButton.OnMouseMove(x, y);

   mExpandPropertiesButtonHovered = false;
   if (GetActiveOptions() > 0)
   {
      if (GetRectLocal().contains(x, y))
      {
         float s = mExpandPropertiesWidth / 2;
         mExpandPropertiesButtonHovered = x > mExpandPropertiesTrianglePos.x - s && x < mExpandPropertiesTrianglePos.x + s;
      }
   }
   return r;
}
void SongCanvasRackSampler::SetSample(Sample* sample)
{
   if (sample == nullptr)
      return;

   //The render thread draws the sample. Lock it out first, it takes the state mutex while rendering.
   std::lock_guard<std::recursive_mutex> renderLock(TheSynth->GetRenderLock());

   std::unique_lock<std::recursive_mutex> lock;
   if (mSongCanvas)
      lock = std::unique_lock<std::recursive_mutex>(mSongCanvas->GetAudioStateMutex());

   ClearStreams();
   if (sample != mSample && mSample)
      delete mSample;
   mSample = sample;

   sample->SetPlayPosition(0);
   mSampleDisplayNameWidth = mSampleDisplayNameWidthDefault;
   if (mSample)
   {
      //Calculate name length for display/truncating purposes.
      TextTruncationSettings tts;
      tts.fontSize = 9;
      float sN = GetStringWidth(TruncateString(mSample->Name(), 160, tts), 8);
      mSampleDisplayNameWidth = MAX(mSampleDisplayNameWidthDefault, sN + 10);

      //Calculate 'long' sample logic.
      if (mSample->LengthInSeconds() < 2)
      {
         mLongSample = false;
      }
      else
      {
         int bSize = mSample->Data()->BufferSize();
         float vols = 0;
         int startOffset = mSample->GetOriginalSampleRate() * 2;

         int numChannels = mSample->NumChannels();
         const int kSearchSize = 500;
         int endSearchIdx = MIN(bSize, startOffset + kSearchSize);
         /*
         float peak = 0;
         float* dch = mSample->Data()->GetChannel(0);
         for (int i = 0; i < bSize; ++i)
         {
            peak = MAX(peak,abs(dch[i]));
         }*/

         for (int chI = 0; chI < numChannels; ++chI)
         {
            auto* ch = mSample->Data()->GetChannel(chI);
            for (int i = startOffset; i < endSearchIdx; ++i)
            {
               vols += abs(ch[i]);
            }
         }
         vols = (vols / (float)numChannels) / (float)kSearchSize;

         if (vols > 0.05f || mSample->LengthInSeconds() >= 10)
            mLongSample = true;
         else
            mLongSample = false;
      }
   }
   mSampleButton.mSample = sample;

   //Go through all our canvas parts and set their sizes.
   if (mSample)
   {
      if (mSCLoadingDone)
      {
         auto r = mSongCanvas->GetAllCanvasElementsOfRack(this);

         //Position of a canvas element. 0 -> measure 0. 1 -> measure max.
         for (auto e : r)
         {
            auto* clip = dynamic_cast<SongCanvasNoteSampler*>(e);
            clip->mTrimStart = 0; //Trimming belonged to the previous sample.
            clip->mDuration = -1;
            clip->mFadeIn = 0;
            clip->mFadeOut = 0;
            clip->mFadeInPoint = .5;
            clip->mFadeInShape = .5;
            clip->mFadeOutPoint = .5;
            clip->mFadeOutShape = .5;
            clip->mCrossPoint = .5;
            clip->mCrossShape = SongCanvasNoteSampler::kDefaultCrossShape;
            ApplyClipLength(clip);
         }
         mSongCanvas->MarkCanvasDirty();
      }
   }
}

void SongCanvasRackSampler::PlaySample(int notePitch)
{
   std::unique_lock<std::recursive_mutex> lock;
   if (mSongCanvas)
      lock = std::unique_lock<std::recursive_mutex>(mSongCanvas->GetAudioStateMutex());
   if (!mSample)
      return;

   KillAudio(); //Restart rather than layering previews.
   ClipStream* stream = AllocateStream();
   stream->mNote = nullptr;
   stream->mActive = true;
   stream->mPreview = true;
   stream->mReleasing = false;
   stream->mEnvelopeRelease = false;
   stream->mPos = 0;
   stream->mStep = std::exp2((notePitch - 48) / 12.0) * mSample->GetOriginalSampleRate() * gInvSampleRateMs / 1000;
   stream->mOffset = 0;
   stream->mGain = 1;
   stream->mFade = 1;
   stream->mUseEnvelope = mADSREnabled;
   if (stream->mUseEnvelope)
   {
      stream->mEnvelope.Clear();
      stream->mEnvelope.Start(gTime, 1, mVoiceParams.mAdsr);
   }
}

void SongCanvasRackSampler::Process(double time)
{
   //PROFILE stuff is in the Song Canvas

   if (!mEnabled || mSample == nullptr || GetMixerBuffer() == nullptr || mSample->IsSampleLoading())
   {
      ClearStreams();
      return;
   }

   int numChannels = 2;

   //We have to manually sync our buffer with the mixer's. Otherwise we trip over a crash in the Load() process over a missing cable.
   //It also looks bad if we don't.
   GetMixerBuffer()->SetNumActiveChannels(numChannels);

   int bufferSize = GetMixerBuffer()->BufferSize();

   //Cleanup
   mWriteBuffer.SetNumActiveChannels(numChannels);
   mWriteBuffer.Clear();

   mSample->LockDataMutex(true);

   ProcessClips(time, bufferSize);
   bool anyActive = false;
   for (const auto& stream : mStreams)
      anyActive |= stream.mActive;

   mSample->LockDataMutex(false);

   //Streams can start and finish within one buffer, so also check what was written.
   for (int ch = 0; ch < numChannels && !anyActive; ++ch)
   {
      for (int i = 0; i < bufferSize && !anyActive; ++i)
         anyActive = mWriteBuffer.GetChannel(ch)[i] != 0;
   }
   if (!anyActive)
      return;

   //Send it over to the mixer.
   for (int ch = 0; ch < mWriteBuffer.NumActiveChannels(); ++ch)
   {
      GetVizBuffer()->WriteChunk(mWriteBuffer.GetChannel(ch), mWriteBuffer.BufferSize(), ch); //This allows the element to bounce.
      Add(GetMixerBuffer()->GetChannel(ch), mWriteBuffer.GetChannel(ch), gBufferSize);
   }
}

void SongCanvasRackSampler::ProcessClips(double time, int bufferSize)
{
   const double msPerBar = TheTransport->MsPerBar();
   const bool tempoChanged = msPerBar != mStreamMsPerBar;
   mStreamMsPerBar = msPerBar;

   const double canvasMeasures = mSongCanvas->GetCanvasLengthInMeasures();
   const double secondsPerMeasure = msPerBar / 1000;
   const double fileRate = mSample->GetOriginalSampleRate();

   //Gather the clips of this rack that can currently be heard.
   std::array<SongCanvasNoteSampler*, kMaxClipsPerBuffer> clips{};
   int numClips = 0;
   double firstMeasure = 0;
   double lastMeasure = 0;
   const bool movingAtStart = mSongCanvas->GetPlayheadMeasures(0, firstMeasure);
   const bool movingAtEnd = mSongCanvas->GetPlayheadMeasures(bufferSize - 1, lastMeasure);
   const bool playing = IsRackEnabled() && (movingAtStart || movingAtEnd);
   //The playhead can start moving partway through a buffer, right after a transport reset.
   if (!movingAtStart)
      firstMeasure = lastMeasure;
   if (!movingAtEnd)
      lastMeasure = firstMeasure;
   if (playing)
   {
      for (auto* note : mSongCanvas->GetAudioNotes())
      {
         if (numClips == kMaxClipsPerBuffer)
            break;
         if (note->GetRackElement() != this || !mSongCanvas->IsLayerActive(note->mRow))
            continue;
         const double start = note->GetStart() * canvasMeasures;
         const double end = note->GetEnd() * canvasMeasures;
         const bool jumps = lastMeasure < firstMeasure; //Looping within this buffer.
         const bool audible = jumps ? (end > firstMeasure && start <= firstMeasure) || (end > lastMeasure && start <= lastMeasure) : (end > firstMeasure && start <= lastMeasure);
         if (audible)
            clips[numClips++] = dynamic_cast<SongCanvasNoteSampler*>(note);
      }
   }

   std::array<SongCanvasCrossfades, kMaxClipsPerBuffer> crossfades;
   for (int c = 0; c < numClips; ++c)
   {
      mSongCanvas->GetCrossfades(clips[c], crossfades[c]);
      crossfades[c].mIn *= secondsPerMeasure;
      crossfades[c].mOut *= secondsPerMeasure;
   }

   //Release streams whose clip is no longer around.
   for (auto& stream : mStreams)
   {
      if (!stream.mActive || stream.mReleasing || stream.mPreview)
         continue;
      if (std::find(clips.begin(), clips.begin() + numClips, stream.mNote) == clips.begin() + numClips)
      {
         //Did the playhead simply run past the end of the clip?
         const double fileEnd = stream.mPos + stream.mStep * bufferSize;
         bool atClipEnd = false;
         for (auto* note : mSongCanvas->GetAudioNotes())
         {
            auto* clip = dynamic_cast<SongCanvasNoteSampler*>(note);
            if (note == stream.mNote && playing && clip)
            {
               const double clipEndPos = (clip->mTrimStart + clip->mDuration * clip->GetPlaybackRate()) * fileRate;
               atClipEnd = stream.mPos < clipEndPos + stream.mStep * 2 && fileEnd >= clipEndPos - stream.mStep * 2;
            }
         }
         ReleaseStream(stream, time, atClipEnd);
      }
   }

   //If the playhead moves further than this from where a stream expects it, the stream jumps to it.
   const double kResyncSeconds = .004;
   const double tolerance = kResyncSeconds * fileRate;

   for (int i = 0; i < bufferSize; ++i)
   {
      const double sampleTime = time + i * gInvSampleRateMs;
      ComputeSliders(i);
      const float volume = mVoiceParams.mVol * mVoiceParams.mVol;

      double measure = 0;
      const bool moving = playing && mSongCanvas->GetPlayheadMeasures(i, measure);

      for (int c = 0; c < numClips; ++c)
      {
         SongCanvasNoteSampler* clip = clips[c];
         const double start = clip->GetStart() * canvasMeasures;
         const double end = clip->GetEnd() * canvasMeasures;
         ClipStream* stream = FindStream(clip);

         if (!moving || measure < start || measure >= end)
         {
            if (stream)
               ReleaseStream(*stream, sampleTime, moving && measure >= end);
            continue;
         }

         const double rate = clip->GetPlaybackRate();
         const double step = rate * fileRate * gInvSampleRateMs / 1000;
         const double target = (clip->mTrimStart + (measure - start) * secondsPerMeasure * rate) * fileRate;

         if (stream)
         {
            //A tempo change moves the target, but the audio should carry on uninterrupted.
            if (tempoChanged && i == 0)
               stream->mOffset = stream->mPos - target;
            else if (std::abs(target + stream->mOffset - stream->mPos) > tolerance)
            {
               ReleaseStream(*stream, sampleTime, false);
               stream = nullptr;
            }
         }

         if (!stream)
         {
            stream = AllocateStream();
            stream->mNote = clip;
            stream->mActive = true;
            stream->mPreview = false;
            stream->mReleasing = false;
            stream->mEnvelopeRelease = false;
            stream->mPos = target;
            stream->mOffset = 0;
            stream->mUseEnvelope = mADSREnabled;
            //Starting at the very beginning of the file keeps the attack intact, anywhere else fades in.
            stream->mGain = (stream->mUseEnvelope || target < tolerance) ? 1.0f : 0.0f;
            if (stream->mUseEnvelope)
            {
               stream->mEnvelope.Clear();
               stream->mEnvelope.Start(sampleTime, 1, mVoiceParams.mAdsr);
            }
         }
         stream->mStep = step;
         stream->mFade = clip->GetFadeLevel((measure - start) * secondsPerMeasure, (end - start) * secondsPerMeasure, crossfades[c]);
      }

      for (auto& stream : mStreams)
      {
         if (stream.mActive)
            RenderStream(stream, sampleTime, i, volume);
      }
   }
}

SongCanvasRackSampler::ClipStream* SongCanvasRackSampler::FindStream(const SongCanvasNote* note)
{
   for (auto& stream : mStreams)
   {
      if (stream.mActive && !stream.mReleasing && stream.mNote == note)
         return &stream;
   }
   return nullptr;
}

SongCanvasRackSampler::ClipStream* SongCanvasRackSampler::AllocateStream()
{
   for (auto& stream : mStreams)
   {
      if (!stream.mActive)
         return &stream;
   }
   for (auto& stream : mStreams)
   {
      if (stream.mReleasing)
         return &stream;
   }
   return &mStreams[0];
}

void SongCanvasRackSampler::ReleaseStream(ClipStream& stream, double time, bool atClipEnd)
{
   stream.mReleasing = true;
   if (stream.mUseEnvelope && atClipEnd)
   {
      stream.mEnvelopeRelease = true;
      stream.mEnvelope.Stop(time, false);
   }
}

void SongCanvasRackSampler::RenderStream(ClipStream& stream, double time, int bufferPos, float volume)
{
   const double kDeclickMs = 2;
   const float fadeStep = gInvSampleRateMs / kDeclickMs;

   if (!stream.mReleasing)
      stream.mGain = MIN(1.0f, stream.mGain + fadeStep);
   else if (!stream.mEnvelopeRelease)
      stream.mGain -= fadeStep;

   const int length = mSample->LengthInSamples();
   if (stream.mGain <= 0 || (stream.mEnvelopeRelease && stream.mEnvelope.IsDone(time)))
   {
      stream.mActive = false;
      return;
   }

   if (stream.mPos >= 0 && stream.mPos < length - 1)
   {
      float gain = stream.mGain * stream.mFade * volume;
      if (stream.mUseEnvelope)
         gain *= stream.mEnvelope.Value(time);

      ChannelBuffer* data = mSample->Data();
      const int pos = static_cast<int>(stream.mPos);
      const float blend = static_cast<float>(stream.mPos - pos);
      for (int ch = 0; ch < mWriteBuffer.NumActiveChannels(); ++ch)
      {
         const float* source = data->GetChannel(MIN(ch, data->NumActiveChannels() - 1));
         mWriteBuffer.GetChannel(ch)[bufferPos] += ofLerp(source[pos], source[pos + 1], blend) * gain;
      }
   }
   else if (stream.mReleasing || stream.mPreview) //A preview ends with the file.
   {
      stream.mActive = false;
   }

   stream.mPos += stream.mStep;
}

void SongCanvasRackSampler::ClearStreams()
{
   for (auto& stream : mStreams)
      stream.mActive = false;
}

void SongCanvasRackSampler::DrawRackGraphics()
{
   //if (gHoveredUIControl)
   //   DrawTextNormal(gHoveredUIControl->Name(),3,6,8);
   mSampleButton.Draw();
   if (GetActiveOptions())
   {
      float rot = 0;
      if (mExpandProperties)
      {
         rot = 90;
         float textYOffset = 25;
         if (mVolumeEnabled)
         {
            mVolumeSlider->Draw();
            float x, y;
            mVolumeSlider->GetPosition(x, y, true);
            float w = mVolumeSlider->GetRect(true).width;
            ofPushStyle();
            ofSetColor(kOptionNameColour);
            float sw = GetStringWidth("volume");
            float centeredX = x + (w - sw) / 2.0f;
            DrawTextNormal("volume", centeredX, y + textYOffset, 13);
            ofPopStyle();
         }
         if (mADSREnabled)
         {
            mADSRDisplay->Draw();
         }
      }
      if (mExpandPropertiesButtonHovered)
      {
         ofPushStyle();
         ofFill();
         ofSetColor(255, 255, 255, 25);
         float triX = mExpandPropertiesTrianglePos.x;
         float s = mExpandPropertiesWidth;
         ofRect(triX - s / 2, 0, s, mHeight, 1);
         ofPopStyle();
      }
      ofPushStyle();
      ofSetColor(0, 0, 0, 150);
      ofFill();
      ofTriangleShaped(mExpandPropertiesTrianglePos.x, mExpandPropertiesTrianglePos.y, MAX(2, mExpandPropertiesWidth - 1), rot);
      ofPopStyle();
   }
}
void SongCanvasRackSampler::SetRackEnabled(bool enabled)
{
   SongCanvasAudioRackElement::SetRackEnabled(enabled);
   if (!enabled)
   {
      KillAudio();
   }
}

float SongCanvasRackSampler::GetPreferredWidth() const
{
   float val = SongCanvasAudioRackElement::GetPreferredWidth();

   val += kSamplerButtonWidthPref;

   int optionsEnabled = mVolumeEnabled + mADSREnabled;
   if (mExpandProperties)
   {
      if (mVolumeEnabled)
         val += kSliderWidthPref;
      if (mADSREnabled)
         val += kADSRWidthPref;


      val += MAX(0, kOptionsPadding * optionsEnabled);
   }
   if (optionsEnabled > 0)
      val += kExpandPropertiesButtonWidthPref;

   return val;
}

void SongCanvasRackSampler::OnPostResize()
{
   SongCanvasAudioRackElement::OnPostResize();
   float workSpace = mWidth - (GetReservedLeftWidth() + GetReservedRightWidth()); //Available workspace.


   //We need to ensure everything fits.
   int optionsActive = GetActiveOptions();

   //3 Algs:

   float paddingTotalWidth = (MAX(0, optionsActive) * kOptionsPadding) * mExpandProperties;
   float sampleButtonWidth;
   float sliderWidth;
   float sliderA1Width = kSamplerButtonWidthPref * 0.6f;
   float adsrWidth;
   float paddingWidth;
   float expandPropertiesWidth;

   float optionsSpaceRequired = 0;
   if (optionsActive > 0)
   {
      optionsSpaceRequired += kExpandPropertiesButtonWidthPref;
      if (mExpandProperties)
         optionsSpaceRequired += (mVolumeEnabled * kSliderWidthPref) + (mADSREnabled * kADSRWidthPref);
   }

   workSpace = MAX(0.5f, workSpace);
   if (kSamplerButtonWidthPref + paddingTotalWidth + optionsSpaceRequired <= workSpace) //0-No Comp
   {
      expandPropertiesWidth = kExpandPropertiesButtonWidthPref;
      sampleButtonWidth = kSamplerButtonWidthPref;
      sliderWidth = kSliderWidthPref;
      adsrWidth = kADSRWidthPref;
      paddingWidth = kOptionsPadding;
   }
   else if (sliderA1Width + optionsSpaceRequired < workSpace) //1-Compress SampleB + Padding
   {
      float range = (kSamplerButtonWidthPref + paddingTotalWidth) - (sliderA1Width); //Working range, also difference.
      float ratio = (workSpace - sliderA1Width - optionsSpaceRequired) / range;

      expandPropertiesWidth = kExpandPropertiesButtonWidthPref;
      sampleButtonWidth = sliderA1Width + (kSamplerButtonWidthPref - sliderA1Width) * ratio;
      paddingWidth = kOptionsPadding * ratio;
      sliderWidth = kSliderWidthPref;
      adsrWidth = kADSRWidthPref;
   }
   else //2-All, padding removed.
   {
      float ratio = workSpace / (sliderA1Width + optionsSpaceRequired);
      expandPropertiesWidth = kExpandPropertiesButtonWidthPref * ratio;
      sampleButtonWidth = sliderA1Width * ratio;
      paddingWidth = 0;
      sliderWidth = kSliderWidthPref * ratio;
      adsrWidth = kADSRWidthPref * ratio;
   }
   mExpandPropertiesWidth = expandPropertiesWidth;

   mSampleButton.SetRect(GetReservedLeftWidth(), 1, MAX(5, sampleButtonWidth), mHeight - 2);

   if (optionsActive > 0)
   {
      float offsetX = GetReservedLeftWidth() + sampleButtonWidth + expandPropertiesWidth / 2;
      mExpandPropertiesTrianglePos = ofVec2f(offsetX, mHeight / 2);
      offsetX += expandPropertiesWidth / 2 + paddingWidth;
      if (mExpandProperties)
      {
         if (mVolumeEnabled)
         {
            mVolumeSlider->ClearOverridePatchCableInputDirection();
            mVolumeSlider->SetPosition(offsetX, 3);
            mVolumeSlider->SetDimensions(sliderWidth, 15);
            offsetX += sliderWidth + paddingWidth;
         }
         if (mADSREnabled)
         {
            mADSRDisplay->SetPosition(offsetX, 3);
            mADSRDisplay->SetDimensions(adsrWidth, mHeight - 6);
            //offsetX += adsrWidth + paddingSize; No other options planned.
         }
      }
      else //When they're not expanded, its good practice to move them to a specific location, to guide the cable hook points.
      {
         if (mVolumeEnabled)
         {
            mVolumeSlider->SetOverridePatchCableInputDirection(ofVec2f(0, 1));
            mVolumeSlider->SetPosition(offsetX, 2);
            mVolumeSlider->SetDimensions(1, 1);
            offsetX += 2;
         }
         if (mADSREnabled)
         {
            mADSRDisplay->SetPosition(offsetX, 2);
            mADSRDisplay->SetDimensions(1, 1);
            //offsetX += adsrWidth + paddingSize; No other options planned.
         }
      }
   }
}
void SongCanvasRackSampler::OnClicked(float x, float y, bool right)
{
   //Clicking the Sampler workspace typically attempts to play the sample  for quick feedback.
   //ofLog() << "Hotcake";
   bool flagUpdateRow = false;
   if (mExpandPropertiesButtonHovered)
   {
      mExpandProperties = !mExpandProperties;
      flagUpdateRow = true;
   }
   else if (mSample)
   {
      int previewMode = static_cast<int>(mSongCanvas->mSamplerAudioPreviewMode);

      if (!mSampleButton.CheckIntercept(x, y))
      {
         if (previewMode == 0 && !mLongSample)
         {
            PlaySample(48);
         }
         if (previewMode == 2) //Always
         {
            PlaySample(48);
         }
      }
   }

   mSampleButton.OnClick(x, y, right);

   SongCanvasAudioRackElement::OnClicked(x, y, right);
   if (flagUpdateRow)
      UpdateRow();
}
void SongCanvasRackSampler::SongCanvasOptionsUpdated()
{
   SongCanvasAudioRackElement::SongCanvasOptionsUpdated();

   mSampleButton.UpdateRect();
}
bool SongCanvasRackSampler::TestIntercepts(float x, float y, bool right)
{
   if (mSampleButton.CheckIntercept(x, y))
      return true;
   return SongCanvasAudioRackElement::TestIntercepts(x, y, right);
}

void SongCanvasRackSampler::FilesDropped(std::vector<std::string> files, int x, int y)
{
   if (files.empty())
      return;
   if (auto* sample = ReadSampleFile(files[0]))
      SetSample(sample);
}

namespace
{
   bool IsSameAudio(Sample* a, Sample* b)
   {
      if (a->LengthInSamples() != b->LengthInSamples() || a->NumChannels() != b->NumChannels() ||
          a->GetOriginalSampleRate() != b->GetOriginalSampleRate())
         return false;

      for (int ch = 0; ch < a->NumChannels(); ++ch)
      {
         const float* data = a->Data()->GetChannel(ch);
         if (!std::equal(data, data + a->LengthInSamples(), b->Data()->GetChannel(ch)))
            return false;
      }
      return true;
   }
}

void SongCanvasRackSampler::SampleDropped(int x, int y, Sample* sample)
{
   //Letting go of a sample over the sampler it came from must not reset its clips.
   if (mSample && IsSameAudio(mSample, sample))
      return;

   Sample* s = new Sample();
   s->LockDataMutex(true);
   s->CopyFrom(sample);
   s->LockDataMutex(false);
   SetSample(s);
}
std::vector<DropdownListElement> SongCanvasRackSampler::GetRightClickOptions()
{
   std::vector<DropdownListElement> options;
   if (!mVolumeEnabled)
      options.push_back({ "Volume", 10 });
   else
      options.push_back({ "remove Volume", 11 });

   if (!mADSREnabled)
      options.push_back({ "ADSR", 14 });
   else
      options.push_back({ "remove ADSR", 15 });

   //options.push_back({ "---", -1 });
   //options.push_back({ "options", 18 });
   return options;
}
void SongCanvasRackSampler::HandleRightClickDropdown(int optionValue)
{
   if (optionValue == 10)
      mVolumeEnabled = true;
   if (optionValue == 11)
      mVolumeEnabled = false;
   if (optionValue == 14)
      mADSREnabled = true;
   if (optionValue == 15)
      mADSREnabled = false;

   /*if (optionValue == 18)
   {
   }*/

   ReloadAudioOptions();
}

void SongCanvasRackSampler::ReloadAudioOptions()
{
   if (mVolumeEnabled)
   {
      mVolumeSlider->SetValue(mMemVolume, NextBufferTime(false));
      mVolumeSlider->SetShowing(true);
   }
   else
   {
      mVolumeSlider->SetShowing(false);
      mMemVolume = mVoiceParams.mVol;
      mVoiceParams.mVol = 0.5f;
      IUIControl::DestroyCablesTargetingControls(std::vector<IUIControl*>{ mVolumeSlider });
   }

   if (mADSREnabled)
   {
      mADSRDisplay->SetShowing(true);
      mVoiceParams.mAdsr = mMemADSR;
   }
   else
   {
      mADSRDisplay->SetShowing(false);
      mMemADSR = mVoiceParams.mAdsr;
      mVoiceParams.mAdsr.Clear();
      mVoiceParams.mAdsr.Set(10, 0, 1, 10);
   }

   UpdateRow();
}

void SongCanvasRackSampler::SetupCanvasPart(SongCanvasNote* element)
{
   element->mCurrentColor = mCanvasSamplerColor;
   element->mCurrentColorGrad = mCanvasSamplerColor2;
   if (mSCLoadingDone)
      ApplyClipLength(dynamic_cast<SongCanvasNoteSampler*>(element));
}
void SongCanvasRackSampler::DrawCanvasNoteGraphics(SongCanvasNote* element, ofRectangle rect)
{
   SongCanvasAudioRackElement::DrawCanvasNoteGraphics(element, rect);

   if (mSample)
   {
      ofPushMatrix();
      ofTranslate(rect.x, rect.y + 9);

      //Draw the part of the buffer covered by this clip.
      auto* clip = dynamic_cast<SongCanvasNoteSampler*>(element);
      DrawAudioBufferSettings drawSettings = mDrawAudioBufferSettings;
      drawSettings.start = clip->mTrimStart * mSample->GetOriginalSampleRate();
      drawSettings.end = mSample->LengthInSamples();
      if (clip->mDuration >= 0)
         drawSettings.end = MIN(drawSettings.end, (float)((clip->mTrimStart + clip->mDuration * clip->GetPlaybackRate()) * mSample->GetOriginalSampleRate()));
      const float clipSamples = drawSettings.end - drawSettings.start;
      drawSettings.end = drawSettings.start + clipSamples * element->mVisibleEnd;
      drawSettings.start += clipSamples * element->mVisibleStart;
      DrawAudioBuffer(rect.width, rect.height - 9, mSample->Data(), drawSettings);

      if (clip->mPitch != 48 && rect.width > 30)
      {
         ofPushStyle();
         ofSetColor(ofColor::white);
         const int semitones = clip->mPitch - 48;
         DrawTextRightJustify((semitones > 0 ? "+" : "") + ofToString(semitones), rect.width - 2, rect.height - 11, 8);
         ofPopStyle();
      }
      ofPopMatrix();

      DrawFades(clip, rect);
   }
}

void SongCanvasRackSampler::DrawFades(SongCanvasNoteSampler* clip, ofRectangle rect)
{
   const float visible = clip->mVisibleEnd - clip->mVisibleStart;
   const double length = (clip->GetEnd() - clip->GetStart()) * mSongCanvas->GetCanvasLengthInMeasures() * TheTransport->MsPerBar() / 1000;
   if (visible <= 0 || length <= 0)
      return;

   //Fades are placed on the whole clip, of which only part may be in view.
   const float width = rect.width / visible;
   const float left = rect.x - clip->mVisibleStart * width;
   const float right = left + width;
   const float top = rect.y;
   const float bottom = rect.y + rect.height;
   double fadeIn, fadeOut;
   clip->GetFades(length, fadeIn, fadeOut);
   const float fadeInX = left + fadeIn / length * width;
   const float fadeOutX = right - fadeOut / length * width;
   SongCanvasCrossfades cross;
   mSongCanvas->GetCrossfades(clip, cross);
   const double measures = (clip->GetEnd() - clip->GetStart()) * mSongCanvas->GetCanvasLengthInMeasures();
   const float crossInWidth = cross.mIn / measures * width;
   const float crossOutWidth = cross.mOut / measures * width;

   ofPushMatrix();
   ofPushStyle();
   ofClipWindow(rect.x, rect.y, rect.width, rect.height, true);

   //A fade runs from silence at its corner of the clip to full level at its handle.
   auto drawFade = [&](float cornerX, float fadeX, double point, double shape)
   {
      const int kSegments = 32;
      auto addCurve = [&]()
      {
         for (int i = 0; i <= kSegments; ++i)
         {
            const float progress = float(i) / kSegments;
            ofVertex(ofLerp(cornerX, fadeX, progress), ofLerp(bottom, top, SongCanvasNoteSampler::ShapeFade(progress, point, shape)));
         }
      };
      ofFill();
      ofSetColor(0, 0, 0, 110);
      ofBeginShape();
      ofVertex(cornerX, top);
      addCurve();
      ofVertex(cornerX, top);
      ofEndShape();
      ofNoFill();
      ofSetColor(255, 255, 255, 220);
      ofSetLineWidth(1);
      ofBeginShape();
      addCurve();
      ofEndShape();
   };
   //The other clip's side of a crossfade is drawn too, as one clip covers the other.
   auto drawCrossfade = [&](float from, float to, double point, double shape)
   {
      ofNoFill();
      ofSetColor(255, 255, 255, 220);
      ofSetLineWidth(1);
      for (int side = 0; side < 2; ++side) //The incoming clip, then the outgoing one.
      {
         const float silentX = side == 0 ? from : to;
         const float fullX = side == 0 ? to : from;
         const double sidePoint = side == 0 ? point : 1 - point;
         ofBeginShape();
         for (int i = 0; i <= 32; ++i)
         {
            const float progress = i / 32.0f;
            ofVertex(ofLerp(silentX, fullX, progress), ofLerp(bottom, top, SongCanvasNoteSampler::CrossfadeCurve(progress, sidePoint, shape)));
         }
         ofEndShape();
      }
   };
   if (cross.mIn > 0)
      drawCrossfade(left, left + crossInWidth, cross.mInPoint, cross.mInShape);
   else if (fadeIn > 0)
      drawFade(left, fadeInX, clip->mFadeInPoint, clip->mFadeInShape);
   if (cross.mOut > 0)
      drawCrossfade(right - crossOutWidth, right, cross.mOutPoint, cross.mOutShape);
   else if (fadeOut > 0)
      drawFade(right, fadeOutX, clip->mFadeOutPoint, clip->mFadeOutShape);

   //A round handle where the curves of a crossfade cross moves that point.
   const bool hovered = mSongCanvas->ShowsFadeHandles(clip);
   auto drawCrossHandle = [&](float from, float to, double point, double shape)
   {
      if (to - from < SongCanvasNoteSampler::kMinWidthForShape)
         return;
      const float x = ofLerp(from, to, point);
      const float y = ofLerp(bottom, top, shape);
      const float radius = SongCanvasNoteSampler::kFadeHandleSize / 2;
      ofFill();
      ofSetColor(255, 255, 255);
      ofCircle(x, y, radius);
      ofNoFill();
      ofSetColor(0, 0, 0);
      ofCircle(x, y, radius);
   };
   //Either clip of the pair shows it, as one of them may cover the other's drawing.
   if (cross.mIn > 0 && (hovered || mSongCanvas->ShowsFadeHandles(cross.mInClip)))
      drawCrossHandle(left, left + crossInWidth, cross.mInPoint, cross.mInShape);
   if (cross.mOut > 0 && (hovered || mSongCanvas->ShowsFadeHandles(cross.mOutClip)))
      drawCrossHandle(right - crossOutWidth, right, cross.mOutPoint, cross.mOutShape);

   if (width >= SongCanvasNoteSampler::kMinWidthForFades && hovered)
   {
      const float size = SongCanvasNoteSampler::kFadeHandleSize;
      for (const auto& [x, crossfaded] : { std::pair<float, bool>(fadeInX, cross.mIn > 0), std::pair<float, bool>(fadeOutX, cross.mOut > 0) })
      {
         if (crossfaded)
            continue;
         const float handleX = std::clamp(x, left + size / 2, right - size / 2) - size / 2;
         ofFill();
         ofSetColor(255, 255, 255);
         ofRect(handleX, top, size, size, 1);
         ofNoFill();
         ofSetColor(0, 0, 0);
         ofRect(handleX, top, size, size, 1);
      }

      //Round handles on each fade bend its curve.
      auto drawShapeHandle = [&](float cornerX, float fadeX, double point, double shape)
      {
         if (std::abs(fadeX - cornerX) < SongCanvasNoteSampler::kMinWidthForShape)
            return;
         const float x = ofLerp(cornerX, fadeX, point);
         const float y = ofLerp(bottom, top, shape);
         ofFill();
         ofSetColor(255, 255, 255);
         ofCircle(x, y, size / 2);
         ofNoFill();
         ofSetColor(0, 0, 0);
         ofCircle(x, y, size / 2);
      };
      if (cross.mIn <= 0)
         drawShapeHandle(left, fadeInX, clip->mFadeInPoint, clip->mFadeInShape);
      if (cross.mOut <= 0)
         drawShapeHandle(right, fadeOutX, clip->mFadeOutPoint, clip->mFadeOutShape);
   }

   ofPopStyle();
   ofPopMatrix();
}


void SongCanvasRackSampler::OnTempoUpdated()
{
   SongCanvasAudioRackElement::OnTempoUpdated();

   //Clips keep their duration in seconds, so they cover a different number of measures.
   auto r = mSongCanvas->GetAllCanvasElementsOfRack(this);
   for (int i = 0; i < r.size(); ++i)
   {
      ApplyClipLength(dynamic_cast<SongCanvasNoteSampler*>(r[i]));
   }
   mSongCanvas->MarkCanvasDirty();
}


void SongCanvasRackSampler::SaveState(FileStreamOut& out)
{
   SongCanvasAudioRackElement::SaveState(out);

   bool hasSample = false;
   if (mSample)
      hasSample = true;
   out << hasSample;
   if (mSample)
      mSample->SaveState(out);

   out << mVolumeEnabled;
   out << mADSREnabled;
   out << mExpandProperties;

   out << mMemVolume;
   mMemADSR = mVoiceParams.mAdsr;
   mMemADSR.SaveState(out);
}
void SongCanvasRackSampler::LoadState(FileStreamIn& in, int rev)
{
   SongCanvasAudioRackElement::LoadState(in, rev);
   mSCLoadingDone = false;

   bool hasSample;
   in >> hasSample;
   if (hasSample)
   {
      auto* sample = new Sample();
      sample->LoadState(in);
      SetSample(sample);
   }

   if (rev >= 1)
   {
      in >> mVolumeEnabled;
      in >> mADSREnabled;
      in >> mExpandProperties;

      in >> mMemVolume;
      mMemADSR.LoadState(in);
   }

   //Forces mixers into stereo. Until mono samplers are a thing... eventually.
   if (GetMixerBuffer())
   {
      GetMixerBuffer()->SetMaxAllowedChannels(2);
   }
   ReloadAudioOptions();
}
void SongCanvasRackSampler::OnLoadFinish()
{
   SongCanvasAudioRackElement::OnLoadFinish();

   mSCLoadingDone = true;
}

///////////////////
///Sample Button///
///////////////////

SongCanvasRackSampler::RackSampleButton::RackSampleButton(SongCanvasRackSampler* owner)
{
   mDrawAudioBufferSettings.maxChannels = 1;
   ofRect(30, 1, 50, 20);
   mOwner = owner;
   mSampleRenderNameSettings.fontSize = 9;
   mSampleRenderNameSettings.cutOffStyle = "";
}
void SongCanvasRackSampler::RackSampleButton::OnMouseMove(float x, float y)
{
   if (mRect.width <= 10)
   {
      mHoveredTotal = false;
      mHoveredName = false;
      mHoveredPlay = false;
      mHoveredStop = false;
      return;
   }
   mHoveredTotal = mRect.contains(x, y);

   x -= mRect.x;
   y -= mRect.y;
   mHoveredName = mHoveredTotal && y < 12;

   if (mRect.width > kMinWidthDrawButtons)
   {
      if (mDrawControlOptions)
         mHoveredPlay = mPlayButtonRect.contains(x, y);
      else
         mHoveredPlay = false;
      mHoveredStop = mStopButtonRect.contains(x, y);
      mHoveredDrag = mDragButtonRect.contains(x, y);
   }
   else
   {
      mHoveredName = false;
      mHoveredPlay = false;
      mHoveredStop = false;
   }
}
bool SongCanvasRackSampler::RackSampleButton::CheckIntercept(float x, float y)
{
   if (!mSample)
   {
      return mHoveredTotal;
   }
   else
   {
      int r = mHoveredPlay + mHoveredStop + mHoveredName + mHoveredDrag;
      if (r > 0)
         return true;
      else
         return false;
   }
}

void SongCanvasRackSampler::RackSampleButton::OnClick(float x, float y, bool right)
{
   if (!mRect.contains(x, y))
      return;
   if (right)
      return;

   if (!mSample)
   {
      mOwner->LoadFileSample();
   }
   else
   {
      if (mHoveredName)
      {
         mOwner->LoadFileSample();
      }
      if (mHoveredPlay)
      {
         mOwner->PlaySample(48);
      }
      if (mHoveredStop)
      {
         mOwner->KillAudio();
      }
      if (mHoveredDrag)
      {
         std::lock_guard<std::recursive_mutex> renderLock(TheSynth->GetRenderLock());
         TheSynth->GrabSample(mSample->Data(), mSample->Name());
         //Grabbing only takes the audio, which would be assumed to use the engine's sample rate. Copy everything.
         TheSynth->GetHeldSample()->CopyFrom(mSample);
      }
   }
}
void SongCanvasRackSampler::RackSampleButton::Draw()
{
   if (mRect.width <= 10) //Don't bother drawing if we're too small.
      return;
   ofPushStyle();
   ofPushMatrix();
   ofTranslate(mRect.x, mRect.y);

   ofSetColor(ofColor(84, 106, 79, 200));
   ofFill();
   ofRect(0, 0, mRect.width, mRect.height);
   ofNoFill();
   if (mSample)
   {
      ofPushMatrix();
      ofTranslate(2, 2);
      DrawAudioBuffer(mRect.width - 4, mRect.height - 2, mSample->Data(), mDrawAudioBufferSettings);
      ofPopMatrix();

      bool clipOptions = mRect.width <= kMinWidthDrawButtons;

      ofSetColor(ofColor(230, 230, 230));
      if (!mOwner->IsHovered())
      {
         mNameDisplayAnimOffset = 0;
         DrawTextNormal(mDisplayName, 2, 9, 9);
      }
      else
      {
         mNameDisplayAnimOffset = MIN(mFullNameWidth - mRect.width + 10, mNameDisplayAnimOffset + ofGetDeltaTime() * 30);
         mNameDisplayAnimOffset = MAX(2, mNameDisplayAnimOffset);
         ofClipWindow(1, 1, mRect.width, mRect.height, false);
         DrawTextNormal(mFullSampleName, 4 - mNameDisplayAnimOffset, 9, 9);
         ofResetClipWindow();
      }

      if (!clipOptions)
      {
         ofPushStyle();
         ofSetColor(ofColor(230, 230, 230));
         ofFill();
         if (mDrawControlOptions)
         {
            ofTriangle(
            mPlayButtonRect.x + 3, mStopButtonRect.y + 3,
            mPlayButtonRect.x + 3, mPlayButtonRect.y + mPlayButtonRect.height - 3,
            mPlayButtonRect.x + mPlayButtonRect.width - 3, mPlayButtonRect.y + mPlayButtonRect.height / 2);
         }
         ofRect(mStopButtonRect.x + 3, mStopButtonRect.y + 3, mStopButtonRect.width - 6, mStopButtonRect.height - 6, 0);

         //Draw the dragButton
         float iX = mDragButtonRect.x - 2;
         float iY = mDragButtonRect.y - 1;
         for (int i = 0; i < 5; ++i)
         {
            float height = (i % 2 == 0) ? 3 : 6;
            float x = iX + 4 + i * 3;
            ofLine(x, iY + 7 - height / 2, x, iY + 7 + height / 2);
         }

         ofPopStyle();
      }

      ofSetColor(ofColor::cyan);
      if (mHoveredName)
         ofRect(0, 0, mRect.width, 12);
      if (mHoveredPlay)
         ofRect(mPlayButtonRect);
      if (mHoveredStop)
         ofRect(mStopButtonRect);
      if (mHoveredDrag)
         ofRect(mDragButtonRect);
   }
   else
   {
      if (mHoveredTotal)
      {
         ofNoFill();
         ofSetColor(ofColor::cyan);
         ofRect(0, 0, mRect.width, mRect.height);
      }
      ofSetColor(ofColor(210, 210, 210));
      DrawTextNormal(mDisplayName, 2, mRect.height / 2 + 5);
   }

   //Drop in a sample notice.
   bool sampleDropNotice = TheSynth->GetHeldSample() && TheSynth->GetHeldSample() != mSample;

   if (sampleDropNotice)
   {
      ofSetColor(255, 255, 255, 45 + sinf(ofGetGlobalTimeSeconds() * 7) * 40);
      ofFill();
      ofRect(0, 0, mRect.width, mRect.height);
   }
   ofPopMatrix();

   ofPopStyle();
}
void SongCanvasRackSampler::RackSampleButton::UpdateRect()
{
   SetRect(mRect.x, mRect.y, mRect.width, mRect.height);
}

void SongCanvasRackSampler::RackSampleButton::SetRect(float x, float y, float width, float height)
{
   mRect = ofRectangle(x, y, width, height);

   if (mSample)
   {
      mDisplayName = StripNameExtension(mSample->Name());
      mFullSampleName = mDisplayName;
      mFullNameWidth = GetStringWidth(mFullSampleName, 9);
      mDisplayName = TruncateString(mDisplayName, width - 5, mSampleRenderNameSettings);
   }
   else
   {
      mDisplayName = TruncateString("Sample", width - 5);
   }
   float miniButtonY = mRect.height - 11;
   float miniXOffset = 2;

   mDrawControlOptions = false;
   auto previewMode = (int)mOwner->mSongCanvas->mSamplerAudioPreviewMode;
   if ((previewMode == 0 && mOwner->mLongSample) || previewMode == 1)
      mDrawControlOptions = true;

   if (mDrawControlOptions)
   {
      mPlayButtonRect = ofRectangle(miniXOffset, miniButtonY, 12, 12);
      miniXOffset += 12;
   }
   mStopButtonRect = ofRectangle(miniXOffset, miniButtonY, 12, 12);

   mDragButtonRect = ofRectangle(width - 18, miniButtonY, 16, 12);
}
void SongCanvasNoteSampler::SaveState(FileStreamOut& out)
{
   SongCanvasNote::SaveState(out);
   out << mPitch;
   out << mTrimStart;
   out << mDuration;
   out << mFadeIn;
   out << mFadeOut;
   out << mFadeInShape;
   out << mFadeOutShape;
   out << mFadeInPoint;
   out << mFadeOutPoint;
   out << mCrossPoint;
   out << mCrossShape;
}
void SongCanvasNoteSampler::LoadState(FileStreamIn& in)
{
   SongCanvasNote::LoadState(in);
   in >> mPitch;
   if (GetSongCanvas()->GetLoadingRev() >= 11)
   {
      in >> mTrimStart;
      in >> mDuration;
   }
   else
   {
      //Older patches only stored the pitch: use the whole sample.
      mTrimStart = 0;
      mDuration = -1;
   }
   if (GetSongCanvas()->GetLoadingRev() >= 13)
   {
      in >> mFadeIn;
      in >> mFadeOut;
   }
   if (GetSongCanvas()->GetLoadingRev() >= 14)
   {
      in >> mFadeInShape;
      in >> mFadeOutShape;
   }
   if (GetSongCanvas()->GetLoadingRev() >= 15)
   {
      in >> mFadeInPoint;
      in >> mFadeOutPoint;
   }
   if (GetSongCanvas()->GetLoadingRev() >= 16)
   {
      in >> mCrossPoint;
      in >> mCrossShape;
   }
}
void SongCanvasNoteSampler::GetFades(double clipSeconds, double& fadeIn, double& fadeOut) const
{
   fadeIn = std::clamp(mFadeIn, 0.0, std::max(clipSeconds, 0.0));
   fadeOut = std::clamp(mFadeOut, 0.0, std::max(clipSeconds - fadeIn, 0.0));
}

double SongCanvasNoteSampler::ShapeFade(double progress, double point, double shape)
{
   progress = std::clamp(progress, 0.0, 1.0);
   point = std::clamp(point, kMinFadePoint, kMaxFadePoint);
   shape = std::clamp(shape, kMinFadePoint, kMaxFadePoint);

   //A smooth curve through (0, 0), the chosen point and (1, 1) that only ever rises (monotone cubic).
   const double width0 = point;
   const double width1 = 1 - point;
   const double rise0 = shape / width0;
   const double rise1 = (1 - shape) / width1;
   const double weight0 = 2 * width1 + width0;
   const double weight1 = width1 + 2 * width0;
   const double middle = (weight0 + weight1) / (weight0 / rise0 + weight1 / rise1);
   auto endSlope = [](double nearWidth, double farWidth, double nearRise, double farRise)
   {
      const double slope = ((2 * nearWidth + farWidth) * nearRise - nearWidth * farRise) / (nearWidth + farWidth);
      return std::clamp(slope, 0.0, 3 * nearRise);
   };

   const bool first = progress < point;
   const double width = first ? width0 : width1;
   const double from = first ? 0 : shape;
   const double to = first ? shape : 1;
   const double fromSlope = first ? endSlope(width0, width1, rise0, rise1) : middle;
   const double toSlope = first ? middle : endSlope(width1, width0, rise1, rise0);
   const double t = (progress - (first ? 0 : point)) / width;
   const double t2 = t * t;
   const double t3 = t2 * t;
   const double level = (2 * t3 - 3 * t2 + 1) * from + (t3 - 2 * t2 + t) * width * fromSlope +
                        (-2 * t3 + 3 * t2) * to + (t3 - t2) * width * toSlope;
   return std::clamp(level, 0.0, 1.0);
}

double SongCanvasNoteSampler::CrossfadeCurve(double progress, double point, double shape)
{
   //Left where it started, this is an exact equal power curve.
   if (point == .5 && shape == kDefaultCrossShape)
      return std::sin(std::clamp(progress, 0.0, 1.0) * PI / 2);
   return ShapeFade(progress, point, shape);
}

float SongCanvasNoteSampler::GetFadeLevel(double position, double clipSeconds, const SongCanvasCrossfades& cross) const
{
   double fadeIn, fadeOut;
   GetFades(clipSeconds, fadeIn, fadeOut);

   double level = 1;
   if (cross.mIn > 0)
      level = std::min(level, CrossfadeCurve(position / cross.mIn, cross.mInPoint, cross.mInShape));
   else if (fadeIn > 0)
      level = std::min(level, ShapeFade(position / fadeIn, mFadeInPoint, mFadeInShape));
   if (cross.mOut > 0) //Seen from its silent end, the outgoing side is mirrored.
      level = std::min(level, CrossfadeCurve((clipSeconds - position) / cross.mOut, 1 - cross.mOutPoint, cross.mOutShape));
   else if (fadeOut > 0)
      level = std::min(level, ShapeFade((clipSeconds - position) / fadeOut, mFadeOutPoint, mFadeOutShape));
   return static_cast<float>(std::clamp(level, 0.0, 1.0));
}

CanvasElement* SongCanvasNoteSampler::CreateDuplicate() const
{
   SongCanvasNoteSampler* element = new SongCanvasNoteSampler(mCanvas);
   element->mCol = mCol;
   element->mRow = mRow;
   element->mOffset = mOffset;
   element->mLength = mLength;
   element->mPitch = mPitch;
   element->mTrimStart = mTrimStart;
   element->mDuration = mDuration;
   element->mFadeIn = mFadeIn;
   element->mFadeOut = mFadeOut;
   element->mFadeInPoint = mFadeInPoint;
   element->mFadeInShape = mFadeInShape;
   element->mFadeOutPoint = mFadeOutPoint;
   element->mFadeOutShape = mFadeOutShape;
   element->mCrossPoint = mCrossPoint;
   element->mCrossShape = mCrossShape;
   element->mFactoryArgs = mFactoryArgs; //Saved to recreate the same type of clip on load.
   element->SetupBase(GetRackElement());
   return element;
}
