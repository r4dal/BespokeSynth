//
// Created by ArkyonVeil on 13/03/2026.
//
///
/// How this works in a nutshell:
///
/// Rack Parts exist as overrides of FlowGrid elements
/// Each Rack part consists of its own subclass, akin to submodules of the Song Canvas
///
/// SongCanvas_CanvasElements are the parts as present in the canvas.
/// They all derive from the same class, but have their behavior customized by calling custom setups/drawing of their rack counterparts.
/// This means that you only really need to mostly work on the Rack Elements for new behavior! <>]

#include "ModularSynth.h"
#include "GroupControl.h"
#include "Looper.h"
#include "SongCanvas.h"
#include "UserPrefs.h"
#include "SongCanvasRackSampler.h"

#include "juce_audio_formats/juce_audio_formats.h"
using namespace juce;

std::string RemoveNonNumericalChars(const std::string& input)
{
   std::string result;
   for (char c : input)
   {
      if (c >= '0' && c <= '9')
      {
         result += c;
      }
   }
   return result;
}


FlowGridElement* SongCanvasRackFactory::Create(const std::string typeName)
{
   //Ark: This isn't particularly sophisticated, but I also don't know any better. Anyone who cares is welcome to redo. <>V
   if ("partenabler" == typeName)
      return new SongCanvasRackEnabler("", mSongCanvas);
   if ("partpulser" == typeName)
      return new SongCanvasRackPulser("", mSongCanvas);
   if ("partkeyer" == typeName)
      return new SongCanvasRackKeyer("", mSongCanvas);
   if ("partsampler" == typeName)
      return new SongCanvasRackSampler("", mSongCanvas);
   if ("partlfo" == typeName)
      return new SongCanvasRackModEnvelope("", mSongCanvas);

   throw std::invalid_argument("SongCanvas loaded an unknown rack type --> " + typeName);
}
SongCanvasRackElement::SongCanvasRackElement(std::string partName, std::string internalName, SongCanvas* songCanvas)
: FlowGridElement(mFlowGridParent, internalName)
{

   SetOwningContainer(songCanvas->GetOwningContainer());
   mElementName = new std::string(partName);
   mSongCanvas = songCanvas;
   mInternalRackID = mSongCanvas->GetInternalRackId();
   mHighlightOutlineColor = ofColor(0, 150, 255);
   mPartNameTruncationSettings.fontSize = kPartNameFontSize;
   UpdatePartNameData();
}


void SongCanvasRackElement::CreateUIControls()
{
   FlowGridElement::CreateUIControls();
   mElementRenameTextBox = mSongCanvas->GetRackRenameTextbox();
}

void SongCanvasRackElement::UpdatePartNameData()
{
   //This is calculated on a need be basis.
   //First get the preferred size of the string, which is capped at around 200~. This is used to determine the room to allocate.
   mRackNameStringPreferredWidth = GetStringWidth(*mElementName, kPartNameFontSize);

   //Now the DisplayPartName is what's seen, as such it may be affected by compression.
   mDisplayPartName = TruncateString(*mElementName, kMaxTextSize * GetCompression(), mPartNameTruncationSettings);
}

float SongCanvasRackElement::GetPreferredWidth() const
{
   return GetReservedPrefLeftWidth() + GetReservedPrefRightWidth();
}

float SongCanvasRackElement::GetReservedPrefLeftWidth() const
{
   float textSize = MAX(GetRenameSpaceUsed(), MAX(GetMinTextSpace(), mRackNameStringPreferredWidth));
   return kLeftWidthPadding + textSize + kPartNameToContentPadding;
}
float SongCanvasRackElement::GetLeftReservedToTextEnd() const
{
   return kLeftWidthPadding + MAX(GetRenameSpaceUsed(), GetStringWidth(mDisplayPartName));
}
float SongCanvasRackElement::GetRenameSpaceUsed() const
{
   return mRenameActive ? mElementRenameTextBox->GetRect().width : 0;
}

void SongCanvasRackElement::SetPartName(std::string newName)
{
   *mElementName = newName;
   UpdatePartNameData();
}

void SongCanvasRackElement::SaveState(FileStreamOut& out)
{
   FlowGridElement::SaveState(out);

   out << *mElementName;
   out << mRackEnabled;
   out << mInternalRackID;

   auto cables = GetPatchCableSources();
   out << (int)cables.size();
   for (auto* cable : cables)
      cable->SaveState(out);
}
void SongCanvasRackElement::LoadState(FileStreamIn& in, int rev)
{
   FlowGridElement::LoadState(in, rev);

   std::string partName;
   in >> partName;
   SetPartName(partName);
   in >> mRackEnabled;
   in >> mInternalRackID;

   int numCables;
   in >> numCables;
   PatchCableSource* dummy = nullptr;
   for (int i = 0; i < numCables; ++i)
   {
      PatchCableSource* readIn;
      if (i < GetPatchCableSources().size())
      {
         readIn = GetPatchCableSources()[i];
      }
      else
      {
         if (dummy == nullptr)
            dummy = new PatchCableSource(this, kConnectionType_Special);
         readIn = dummy;
      }
      readIn->LoadState(in);
   }
   UpdatePartNameData();
}
void SongCanvasRackElement::OnClicked(float x, float y, bool right)
{
   FlowGridElement::OnClicked(x, y, right);
   if (right)
   {
      mSongCanvas->OpenRightClickRackMenu(this);
   }
   else
   {
      if (mFlowGridParent->GetDraggedGridElement() == this) //Suppresses renaming if being dragged.
      {
         mLastClickTime = 0;
      }

      if (TheSynth->GetGlobalTime() < mLastClickTime + 0.5)
      {
         if (x > GetReservedLeftWidth())
            return; //Only register rename attempts in the first half of the part. IE, where part names are.
         mBufferQuickRename = true;
         mLastClickTime = 0;
      }
      else
      {
         mLastClickTime = TheSynth->GetGlobalTime();
      }
   }
}
bool SongCanvasRackElement::MouseMoved(float x, float y)
{
   bool val = FlowGridElement::MouseMoved(x, y);

   if (mFlowGridParent->GetDraggedGridElement() == this)
   {
      mBufferQuickRename = false;
   }

   return val;
}
void SongCanvasRackElement::MouseReleased()
{
   FlowGridElement::MouseReleased();

   if (mBufferQuickRename)
   {
      mSongCanvas->SetRackElementRenameState(this, true);
      mBufferQuickRename = false;
   }
}

void SongCanvasRackElement::DrawModule()
{
   FlowGridElement::DrawModule();
   ofPushStyle();

   ofSetColor(ofColor::white);
   if (mExciteWiggle > 0) //Make the outline bounce for extra visual satisfaction.
   {
      float excConst = mExciteWiggle + sin(SC_ANIMATE_SIN_VALUE) * 0.2F;
      if (mExcitePower < excConst)
         mExcitePower = excConst;
   }
   mExcitePower = MAX(0, mExcitePower - ofGetLastFrameTime() * 2);
   mExciteDrag = ofLerp(mExciteDrag, mExcitePower, ofGetLastFrameTime() * 12);
   mOutlineThickness = 0.8F + mExciteDrag * 1.2 + mExciteConstant;

   //The whole part lights up while one of its clips plays.
   const bool playing = mRackEnabled && mSongCanvas->IsEnabled() && mSongCanvas->IsRackActive(this);
   //A clip so short that it already ended before being drawn still flashes.
   if (mPendingFlash && !playing && mRackEnabled)
      mPlayGlow = 1;
   mPendingFlash = false;
   mPlayGlow = StepPlayGlow(mPlayGlow, playing);
   if (mPlayGlow > 0.01f)
   {
      ofPushStyle();
      ofFill();
      const ofColor lit = ofColor::lerp(mMainColor, ofColor::white, 0.2f);
      ofSetColor(lit.r, lit.g, lit.b, 110 * mPlayGlow);
      ofRect(0, 0, mWidth, mHeight);
      ofNoFill();
      const ofColor edge = ofColor::lerp(mOutlineColor, ofColor::white, 0.3f);
      ofSetLineWidth(0.8f + 0.3f * mPlayGlow);
      ofSetColor(edge.r, edge.g, edge.b, 255 * mPlayGlow);
      ofRect(0, 0, mWidth, mHeight);
      ofPopStyle();
   }
   DrawExtendedBaseGraphics();

   //Unique rack graphics are drawn here...
   DrawRackGraphics();

   if (mRenameActive)
   {
      //mElementRenameTextBox->SetPosition(rPos.x, rPos.y + mHeight / 2);
      mElementRenameTextBox->SetPosition(4, 7);
      mElementRenameTextBox->Draw();

      if (mLastRenameSize != mElementRenameTextBox->GetRect(true).width)
      {
         mLastRenameSize = mElementRenameTextBox->GetRect(true).width;
         UpdateRow();
      }

      if (mElementRenameTextBox->GetActiveKeyboardFocus() != mElementRenameTextBox)
      {
         mSongCanvas->SetRackElementRenameState(this, false);
      }
   }
   else
   {
      if (mWidth >= 30)
      {
         DrawTextNormal(mDisplayPartName, kLeftWidthPadding, mHeight / 2 + 5.5);
      }
   }
   if (!mRackEnabled)
   {
      ofFill();
      ofSetColor({ 0, 0, 0, 125 });
      ofRect(GetRectLocal());
   }

   ofPopStyle();
}

float SongCanvasRackElement::ConstrainNoteResize(SongCanvasNote* element, float input, bool isStartEdge)
{
   const float minLength = 1.0f / 64 / mSongCanvas->GetCanvasLengthInMeasures();
   if (isStartEdge)
      return MIN(input, element->GetEnd() - minLength);
   return MAX(input, element->GetStart() + minLength);
}

///////////////////
///AUDIO GENERIC///
///////////////////

SongCanvasAudioRackElement::~SongCanvasAudioRackElement()
{
   RemoveUIControl(mChannelPicker);
}
void SongCanvasAudioRackElement::DrawExtendedBaseGraphics()
{
   float highlight = 0;
   IAudioSource* audioSource = dynamic_cast<IAudioSource*>(this);
   if (audioSource)
   {
      RollingBuffer* vizBuff = audioSource->GetVizBuffer();
      int numSamples = std::min(500, vizBuff->Size());
      float sample;
      float mag = 0;
      for (int ch = 0; ch < vizBuff->NumChannels(); ++ch)
      {
         for (int i = 0; i < numSamples; ++i)
         {
            sample = vizBuff->GetSample(i, ch);
            mag += sample * sample;
         }
      }
      mag /= numSamples * vizBuff->NumChannels();
      mag = sqrtf(mag);
      mag = sqrtf(mag);
      mag *= 3;
      mag = ofClamp(mag, 0, 1);

      if (UserPrefs.draw_module_highlights.Get())
         highlight = mag * .15f;
   }

   /* TODO Make it blend white for extra highlight power.
   ofColor color = ofColor::green;
   float backgroundAlpha = IsEnabled() ? 180 : 120;
   if (IsEnabled())
      color = ofColor(color.r * (.25f + highlight), color.g * (.25f + highlight), color.b * (.25f + highlight), backgroundAlpha);
   else
      color = ofColor(color.r * .2f, color.g * .2f, color.b * .2f, backgroundAlpha);
*/

   SetExciteConstant(highlight * 10);
   mChannelPicker->Draw();
}

void SongCanvasAudioRackElement::CreateUIControls()
{
   SongCanvasRackElement::CreateUIControls();

   mChannelPicker = new TextEntry(this, "mixer", mWidth - 36, mHeight / 2, 2, &mMixerIndex, 0, 99);
   mChannelPicker->SetCableTargetable(false);
   mChannelPicker->SetRequireEnter(false);
}

void SongCanvasAudioRackElement::SetMixer(SongCanvasMixer* mixer)
{
   if (mixer == nullptr)
   {
      mMixer = nullptr;
      mMixerIndex = -1;
      mMixerBuffer = nullptr;
      return;
   }
   mMixer = mixer;
   mMixerIndex = mMixer->mMixerIndex;
   mMixerBuffer = mMixer->GetBuffer();
}
void SongCanvasAudioRackElement::TextEntryComplete(TextEntry* entry)
{
   SwapMixers(mMixerIndex);
   mSongCanvas->SetMixerIdHighlight(mMixerIndex);
}

void SongCanvasAudioRackElement::OnPostResize()
{
   SongCanvasRackElement::OnPostResize();
   mChannelPicker->SetPosition(mWidth - 26, GetCenteredElementY(mChannelPicker));
}
bool SongCanvasAudioRackElement::MouseMoved(float x, float y)
{
   if (mChannelPicker->GetRect(true).grow(2).contains(x, y))
      mSongCanvas->SetMixerIdHighlight(mMixerIndex);
   return SongCanvasRackElement::MouseMoved(x, y);
}
void SongCanvasAudioRackElement::SaveState(FileStreamOut& out)
{
   SongCanvasRackElement::SaveState(out);
   out << mMixerIndex;
}
void SongCanvasAudioRackElement::LoadState(FileStreamIn& in, int rev)
{
   mLoading = true;
   SongCanvasRackElement::LoadState(in, rev);
   in >> mMixerIndex;
   SetMixer(mSongCanvas->GetMixerRef(mMixerIndex));
   mLoading = false;
}
void SongCanvasAudioRackElement::SwapMixers(int newIndex)
{
   if (mLoading)
      return;
   mMixerIndex = -1;
   mMixer = nullptr;
   SetMixer(mSongCanvas->GetMixer(newIndex));
}


/////////////
///Enabler///
/////////////

SongCanvasRackEnabler::SongCanvasRackEnabler(const std::string& partName, SongCanvas* songCanvas)
: SongCanvasRackElement(partName, GetFlowGridElementType(), songCanvas)
{
   SetColor(ofColor::white);
}
SongCanvasRackEnabler::~SongCanvasRackEnabler()
{
   RemovePatchCableSource(mEnablerCable);
   RemovePatchCableSource(mFadeCable);
}
namespace
{
   bool IsSlider(IUIControl* control)
   {
      return dynamic_cast<FloatSlider*>(control) != nullptr;
   }
}

void SongCanvasRackEnabler::CreateUIControls()
{
   SongCanvasRackElement::CreateUIControls();
   mEnablerCable = new PatchCableSource(this, kConnectionType_UIControl);
   this->AddPatchCableSource(mEnablerCable);
   mEnablerCable->SetAllowMultipleTargets(true);
   mEnablerCable->SetColor(GetCableColor());
   mEnablerCable->SetTooltip("on/off: what is switched on while a clip plays", !K(showTargetName));
   mFadeCable = new PatchCableSource(this, kConnectionType_UIControl);
   this->AddPatchCableSource(mFadeCable);
   //A slider that the fades of the clips change, such as a volume. Orange, to tell it from the other output.
   mFadeCable->SetColor(IDrawableModule::GetColor(kModuleCategory_Modulator));
   mFadeCable->SetTooltip("value: faded by the fades of the clips, such as a volume", !K(showTargetName));
   //Only a slider can be faded.
   mFadeCable->SetControlFilter(IsSlider);
}


void SongCanvasRackEnabler::OnEnter(SongCanvasNote* element, double time)
{
   mEnablerCable->AddHistoryEvent(time, true, 0);

   Excite(1);
   SetExciteWiggle(0.6);
   for (auto* cable : mEnablerCable->GetPatchCables())
   {
      IUIControl* uicontrol = dynamic_cast<IUIControl*>(cable->GetTarget());
      if (uicontrol)
      {
         uicontrol->SetValue(!mEnablerInverted, time);
      }
   }
}
void SongCanvasRackEnabler::OnExit(SongCanvasNote* element, double time)
{
   mEnablerCable->AddHistoryEvent(time, false, 0);

   SetExciteWiggle(0);

   for (auto* cable : mEnablerCable->GetPatchCables())
   {
      IUIControl* uicontrol = dynamic_cast<IUIControl*>(cable->GetTarget());
      if (uicontrol)
      {
         //While another playing clip drives the same control, it keeps what that clip wants.
         auto* other = element != nullptr ? mSongCanvas->GetOtherPlayingEnabler(uicontrol, element) : nullptr;
         uicontrol->SetValue(other != nullptr ? !other->mEnablerInverted : mEnablerInverted, time);
      }
   }
}

bool SongCanvasRackEnabler::Drives(const IUIControl* control) const
{
   for (auto* cable : mEnablerCable->GetPatchCables())
   {
      if (dynamic_cast<IUIControl*>(cable->GetTarget()) == control)
         return true;
   }
   return false;
}
namespace
{
   struct EnablerColor
   {
      const char* name;
      ofColor color;
      bool dark{ false }; //Too dark to see on its own, so it gets a grey edge.
      bool light{ false }; //Too light for white text, so its clips use dark text.
   };

   const std::array<EnablerColor, SongCanvasRackEnabler::kNumColors> kEnablerPalette{ {
   { "red", ofColor(225, 80, 80) },
   { "orange", ofColor(235, 145, 50) },
   { "yellow", ofColor(220, 205, 70) },
   { "teal", ofColor(50, 190, 170) },
   { "blue", ofColor(75, 135, 235) },
   { "purple", ofColor(150, 105, 230) },
   { "pink", ofColor(225, 95, 175) },
   { "grey", ofColor(205, 202, 192), false, true },
   { "lime", ofColor(150, 215, 60) },
   { "green", ofColor(55, 170, 85) },
   { "sky", ofColor(105, 205, 245) },
   { "magenta", ofColor(210, 50, 220) },
   { "navy", ofColor(50, 55, 165) },
   { "black", ofColor(18, 18, 18), true },
   { "petrol", ofColor(30, 105, 115) },
   } };

   const ofColor kDarkColorEdge(150, 150, 150);
   const int kInvertOption = 10;
   const int kFirstColorOption = 100;

   ofColor ScaleColor(ofColor color, float scale)
   {
      return ofColor(color.r * scale, color.g * scale, color.b * scale);
   }
}

void SongCanvasRackEnabler::HandleRightClickDropdown(int optionValue)
{
   if (optionValue == kInvertOption)
   {
      //Fades only apply to clips that switch things on.
      ScopedMutex audioMutex(TheSynth->GetAudioMutex(), "SongCanvas rack");
      std::lock_guard<std::recursive_mutex> lock(mSongCanvas->GetAudioStateMutex());
      ReleaseFade(gTime);
      mEnablerInverted = !mEnablerInverted;
      ApplyRackColor();
      RefreshCanvasParts();
   }
   else if (optionValue >= kFirstColorOption && optionValue < kFirstColorOption + kNumColors)
   {
      SetColorIndex(optionValue - kFirstColorOption);
   }
}
std::vector<DropdownListElement> SongCanvasRackEnabler::GetRightClickOptions()
{
   std::vector<DropdownListElement> options{ DropdownListElement{ mEnablerInverted ? "revert" : "invert", kInvertOption } };
   for (int i = 0; i < kNumColors; ++i)
   {
      std::string label = std::string("color: ") + kEnablerPalette[i].name;
      options.push_back(DropdownListElement{ label, kFirstColorOption + i });
   }
   return options;
}
namespace
{
   void CollectLoopers(IClickable* target, std::vector<Looper*>& loopers, int depth)
   {
      auto* control = dynamic_cast<IUIControl*>(target);
      if (control == nullptr)
         return;
      IDrawableModule* module = control->GetModuleParent();
      if (module == nullptr || module->IsDeleted())
         return;
      if (auto* looper = dynamic_cast<Looper*>(module))
      {
         if (std::find(loopers.begin(), loopers.end(), looper) == loopers.end())
            loopers.push_back(looper);
      }
      else if (depth < 8 && dynamic_cast<GroupControl*>(module) != nullptr) //The limit guards against groups that control each other.
      {
         for (auto* source : module->GetPatchCableSources())
         {
            for (auto* cable : source->GetPatchCables())
               CollectLoopers(cable->GetTarget(), loopers, depth + 1);
         }
      }
   }
}
void SongCanvasRackEnabler::GetLoopers(std::vector<Looper*>& loopers) const
{
   loopers.clear();
   for (auto* cable : mEnablerCable->GetPatchCables())
      CollectLoopers(cable->GetTarget(), loopers, 0);
}
FloatSlider* SongCanvasRackEnabler::GetFadeSlider() const
{
   return dynamic_cast<FloatSlider*>(mFadeCable->GetTarget());
}
void SongCanvasRackEnabler::ApplyPendingFadeRestore(double time)
{
   if (!mFadePendingRestore)
      return;
   mFadePendingRestore = false;
   if (auto* slider = GetFadeSlider())
      slider->SetValue(mFadeRestoreValue, time);
}
void SongCanvasRackEnabler::UpdateFade(float level, double time)
{
   ApplyPendingFadeRestore(time);
   FloatSlider* slider = CanFade() ? GetFadeSlider() : nullptr;
   if (level >= 1 || slider != mFadedSlider)
      ReleaseFade(time);
   if (level >= 1 || slider == nullptr)
      return;

   if (mFadedSlider == nullptr)
   {
      mFadedSlider = slider;
      mFadeRestoreValue = slider->GetValue();
      mFadeLastValue = mFadeRestoreValue;
   }
   else if (slider->GetValue() != mFadeLastValue) //Changed by typing, a controller or while paused: the new original.
      mFadeRestoreValue = slider->GetValue();
   if (slider->IsMouseDown()) //The user is setting the level to fade to.
   {
      mFadeRestoreValue = slider->GetValue();
      mFadeLastValue = mFadeRestoreValue;
      return;
   }
   slider->SetValue(ofLerp(slider->GetMin(), mFadeRestoreValue, level), time);
   mFadeLastValue = slider->GetValue();
}
void SongCanvasRackEnabler::ReleaseFade(double time)
{
   if (mFadedSlider == nullptr)
      return;
   FloatSlider* slider = mFadedSlider;
   mFadedSlider = nullptr;
   //A value that was changed since the last step is the user's, so it is left as it is.
   if (!slider->GetModuleParent()->IsDeleted() && !slider->IsMouseDown() && slider->GetValue() == mFadeLastValue)
      slider->SetValue(mFadeRestoreValue, time);
}
void SongCanvasRackEnabler::PostRepatch(PatchCableSource* cableSource, bool fromUserClick)
{
   //Reconnecting the value cable, so put the old one back.
   if (cableSource != mFadeCable || mFadedSlider == nullptr)
      return;
   ScopedMutex audioMutex(TheSynth->GetAudioMutex(), "SongCanvas rack");
   std::lock_guard<std::recursive_mutex> lock(mSongCanvas->GetAudioStateMutex());
   if (GetFadeSlider() != mFadedSlider)
      ReleaseFade(gTime);
}
int SongCanvasRackEnabler::GetHighlightedRightClickOption() const
{
   return mColorIndex == -1 ? -1 : kFirstColorOption + mColorIndex;
}
void SongCanvasRackEnabler::SetColorIndex(int index)
{
   mColorIndex = CLAMP(index, 0, kNumColors - 1);
   ApplyRackColor();
   RefreshCanvasParts();
}
void SongCanvasRackEnabler::AssignUnusedColor()
{
   std::array<int, kNumColors> useCount{};
   for (auto* rack : mSongCanvas->GetAllRackElements())
   {
      auto* other = dynamic_cast<SongCanvasRackEnabler*>(rack);
      if (other != nullptr && other != this && other->mColorIndex != -1)
         ++useCount[other->mColorIndex];
   }
   SetColorIndex(std::min_element(useCount.begin(), useCount.end()) - useCount.begin());
}
ofColor SongCanvasRackEnabler::GetPaletteColor() const
{
   if (mColorIndex == -1)
      return ofColor(180, 180, 180);
   return kEnablerPalette[mColorIndex].color;
}
ofColor SongCanvasRackEnabler::GetCableColor() const
{
   //The on/off output matches the part. A black dot would vanish, so it uses the grey edge colour.
   return HasDarkColor() ? kDarkColorEdge : GetPaletteColor();
}
void SongCanvasRackEnabler::ApplyRackColor()
{
   if (mEnablerCable != nullptr)
      mEnablerCable->SetColor(GetCableColor());

   if (HasDarkColor())
   {
      //The usual faint fill and outline would vanish, so fill it strongly and give it a grey edge.
      const ofColor color = GetPaletteColor();
      const ofColor edge = kDarkColorEdge;
      SetColorsManually(ofColor(color.r, color.g, color.b, mEnablerInverted ? 90 : 230), ofColor(edge.r, edge.g, edge.b, 180),
                        ofColor(color.r, color.g, color.b, 170), ofColor(edge.r, edge.g, edge.b, 240));
   }
   else if (mEnablerInverted)
   {
      SetColor(ScaleColor(GetPaletteColor(), .25f));
      SetColorOutline(GetPaletteColor());
   }
   else if (HasLightColor())
   {
      //The usual faint fill turns a white rack grey, so draw it a bit stronger.
      const ofColor color = GetPaletteColor();
      SetColorsManually(ofColor(color.r, color.g, color.b, 45), ofColor(color.r, color.g, color.b, 170),
                        ofColor(color.r, color.g, color.b, 70), ofColor(color.r, color.g, color.b, 200));
   }
   else
   {
      SetColor(GetPaletteColor());
   }
}
bool SongCanvasRackEnabler::HasDarkColor() const
{
   return mColorIndex != -1 && kEnablerPalette[mColorIndex].dark;
}
bool SongCanvasRackEnabler::HasLightColor() const
{
   return mColorIndex != -1 && kEnablerPalette[mColorIndex].light;
}
void SongCanvasRackEnabler::RefreshCanvasParts()
{
   for (auto* note : mSongCanvas->GetAllCanvasElementsOfRack(this))
      SetupCanvasPart(note);
}
void SongCanvasRackEnabler::SaveState(FileStreamOut& out)
{
   SongCanvasRackElement::SaveState(out);
   out << mEnablerInverted;
   out << mColorIndex;
   //Other modules may already be saved in the middle of a fade, so remember what to put back.
   out << (mFadedSlider != nullptr || mFadePendingRestore);
   out << mFadeRestoreValue;
}
void SongCanvasRackEnabler::LoadState(FileStreamIn& in, int rev)
{
   SongCanvasRackElement::LoadState(in, rev);
   in >> mEnablerInverted;
   int colorIndex = -1;
   if (rev >= 2)
      in >> colorIndex;
   if (rev >= 3)
   {
      in >> mFadePendingRestore;
      in >> mFadeRestoreValue;
   }
   if (colorIndex >= 0)
      SetColorIndex(colorIndex);
   else
      AssignUnusedColor();
}
void SongCanvasRackEnabler::DrawRackGraphics()
{
}
void SongCanvasRackEnabler::OnPostResize()
{
   SongCanvasRackElement::OnPostResize();
   //The two outputs sit side by side: on/off on the left, the value on the right. They stay inside the rack.
   const float kHalfSpacing = 7;
   ofVec2f center = GetOutputPos();
   center.x = std::min(center.x, mWidth - kHalfSpacing - 6);
   mEnablerCable->SetManualPosition(center - ofVec2f(kHalfSpacing, 0));
   mFadeCable->SetManualPosition(center + ofVec2f(kHalfSpacing, 0));
}

void SongCanvasRackEnabler::SetupCanvasPart(SongCanvasNote* element)
{
   //Clips use darkened shades of the rack colour, so the white clip text stays readable.
   element->mDarkText = HasLightColor();
   if (mEnablerInverted)
   {
      element->mCurrentColor = ScaleColor(GetPaletteColor(), element->mDarkText ? .68f : .45f);
      element->mCurrentColorGrad = ScaleColor(GetPaletteColor(), element->mDarkText ? .56f : .22f);
      element->mTextDrawYOffset = 2;
   }
   else
   {
      element->mCurrentColor = ScaleColor(GetPaletteColor(), element->mDarkText ? .88f : .75f);
      element->mCurrentColorGrad = ScaleColor(GetPaletteColor(), element->mDarkText ? .74f : .42f);
      element->mTextDrawYOffset = 0;
   }
}
void SongCanvasRackEnabler::DrawCanvasNoteGraphics(SongCanvasNote* element, ofRectangle rect)
{
   if (CanFade())
      mSongCanvas->DrawClipFades(element, rect);
   if (!mEnablerInverted)
      mSongCanvas->DrawClipLoopBar(element, rect);

   if (mEnablerInverted)
   {
      ofRectangle seamRect = rect;
      seamRect.height = MIN(rect.y, 2);
      ofSetColor(HasDarkColor() ? kDarkColorEdge : GetPaletteColor()); //Draw a seam.
      ofRect(seamRect, 0);
   }

   if (HasDarkColor())
   {
      ofPushStyle();
      ofNoFill();
      ofSetLineWidth(1);
      ofSetColor(kDarkColorEdge);
      ofRect(rect, 2);
      ofPopStyle();
   }
}

/////////////
///Pulser///
/////////////


SongCanvasRackPulser::SongCanvasRackPulser(const std::string& partName, SongCanvas* songCanvas)
: SongCanvasRackElement(partName, GetFlowGridElementType(), songCanvas)
{
}
SongCanvasRackPulser::~SongCanvasRackPulser()
{
   this->RemovePatchCableSource(mPulserCable);
   TheTransport->RemoveListener(this);
   RemoveUIControl(mIntervalSelector);
   mIntervalSelector->Delete();
}

void SongCanvasRackPulser::CreateUIControls()
{
   SongCanvasRackElement::CreateUIControls();

   mPulserCable = new PatchCableSource(this, kConnectionType_Pulse);
   this->AddPatchCableSource(mPulserCable);
   mPulserCable->SetAllowMultipleTargets(true);

   mIntervalSelector = new DropdownList(this, "interval", mWidth - 50, 3, (int*)(&mPulserInterval));
   mIntervalSelector->AddLabel("16", kInterval_16);
   mIntervalSelector->AddLabel("8", kInterval_8);
   mIntervalSelector->AddLabel("4", kInterval_4);
   mIntervalSelector->AddLabel("3", kInterval_3);
   mIntervalSelector->AddLabel("2", kInterval_2);
   mIntervalSelector->AddLabel("1n", kInterval_1n);
   mIntervalSelector->AddLabel("2n", kInterval_2n);
   mIntervalSelector->AddLabel("4n", kInterval_4n);
   mIntervalSelector->AddLabel("4nt", kInterval_4nt);
   mIntervalSelector->AddLabel("8n", kInterval_8n);
   mIntervalSelector->AddLabel("8nt", kInterval_8nt);
   mIntervalSelector->AddLabel("16n", kInterval_16n);
   mIntervalSelector->AddLabel("16nt", kInterval_16nt);
   mIntervalSelector->AddLabel("32n", kInterval_32n);
   mIntervalSelector->AddLabel("64n", kInterval_64n);
}
void SongCanvasRackPulser::Init()
{
   SongCanvasRackElement::Init();
   mTransportListenerInfo = TheTransport->AddListener(this, mPulserInterval, OffsetInfo(0, true), true);
   UpdateMode();
}
void SongCanvasRackPulser::OnPostResize()
{
   mPulserCable->SetManualPosition(GetOutputPos());
   if (!mOnePulseMode)
   {
      mIntervalSelector->SetPosition(GetReservedLeftWidth(), mHeight / 4 + 1);
      if (mWidth < GetLeftReservedToTextEnd() + GetReservedRightWidth() + mIntervalSelector->GetRect().width)
      {
         mIntervalSelector->SetShowing(false);
      }
      else
      {
         mIntervalSelector->SetShowing(true);
      }
   }
}

void SongCanvasRackPulser::OnEnter(SongCanvasNote* element, double time)
{
   if (mOnePulseMode)
   {
      double time = NextBufferTime(mSongCanvas);
      const std::vector<IPulseReceiver*>& receivers = mPulserCable->GetPulseReceivers();
      mPulserCable->AddHistoryEvent(time, true, 0);
      mPulserCable->AddHistoryEvent(time + 15, false);
      Excite(1);
      for (auto* receiver : receivers)
         receiver->OnPulse(time, 1, 0);
   }
}
void SongCanvasRackPulser::OnExit(SongCanvasNote* element, double time)
{
}

void SongCanvasRackPulser::OnTimeEvent(double time)
{
   std::lock_guard<std::recursive_mutex> lock(mSongCanvas->GetAudioStateMutex());
   if (mOnePulseMode || IsDeleted())
      return;
   if (IsEnabled() && mSongCanvas->IsEnabled() && mSongCanvas->IsRackActive(this))
   {
      const std::vector<IPulseReceiver*>& receivers = mPulserCable->GetPulseReceivers();
      mPulserCable->AddHistoryEvent(time, true, 0);
      mPulserCable->AddHistoryEvent(time + 15, false);
      Excite(1);
      for (auto* receiver : receivers)
         receiver->OnPulse(time, 1, 0);
   }
}


float SongCanvasRackPulser::GetPreferredWidth() const
{
   float val = SongCanvasRackElement::GetPreferredWidth();
   if (!mOnePulseMode)
      val += mIntervalSelector->GetRect(true).width;
   return val;
}

void SongCanvasRackPulser::SetupCanvasPart(SongCanvasNote* element)
{
   if (!mOnePulseMode) //Interval mode
   {
      element->mCurrentColor = mCanvasPulserColor;
      element->mCurrentColorGrad = ofColor(
      MAX(0, element->mCurrentColor.r - 90),
      MAX(0, element->mCurrentColor.g - 90),
      MAX(0, element->mCurrentColor.b - 90));
   }
   else //One Pulse
   {
      element->mCurrentColor = mCanvasOnePulseColor;
      element->mTextDrawXOffset = 4;
      element->mCurrentColorGrad = ofColor(
      MAX(0, element->mCurrentColor.r - 30),
      MAX(0, element->mCurrentColor.g - 30),
      MAX(0, element->mCurrentColor.b - 30));
   }
}
void SongCanvasRackPulser::DrawCanvasNoteGraphics(SongCanvasNote* element, ofRectangle rect)
{
   if (mOnePulseMode)
   {
      ofPushStyle();
      ofSetColor(200, 200, 0);
      ofRect(rect.x, rect.y, 2, rect.height, 0);
      ofPopStyle();
   }
   else
   {
      ofPushStyle();
      float interval = TheTransport->CountInStandardMeasure(mPulserInterval);
      float lengthSizePixels = element->GetCanvas()->GetLengthUnitWidth();
      float intervalSpacing = lengthSizePixels / interval;

      float offset;
      offset = element->mOffset * (rect.width / element->mLength); //Normally we use this, but if dragging, this isn't correct anymore so we need to calculate it in real time.
      float startX = rect.x;
      if (element->GetHighlighted())
      {
         int pRow, pCol;
         float pOffset;
         element->GetDragDestinationDataUnquantized(ofVec2f(rect.x, rect.y), pRow, pCol, pOffset);
         offset = pOffset * (rect.width / element->mLength);
      }
      ofSetColor(200, 200, 0, 150);
      ofSetLineWidth(0.75f);
      int i = 0;
      while (i * intervalSpacing - offset < rect.width - 0.5f)
      {
         float lX = startX - offset + i * intervalSpacing;
         if (lX < rect.x - 0.5f)
         {
            i++;
            continue;
         }
         ofLine(lX, rect.y + rect.height / 2, lX, rect.y + rect.height - 1.5f);
         i++;
      }

      ofPopStyle();
   }
}

void SongCanvasRackPulser::HandleRightClickDropdown(int optionValue)
{
   if (optionValue == 10)
   {
      mOnePulseMode = true;
      UpdateRow();
   }
   else if (optionValue == 11)
   {
      mOnePulseMode = false;
      UpdateRow();
   }
   UpdateMode();
}

std::vector<DropdownListElement> SongCanvasRackPulser::GetRightClickOptions()
{
   if (mOnePulseMode)
   {
      return std::vector{ DropdownListElement{ "interval mode", 11 } };
   }
   return std::vector{ DropdownListElement{ "one pulse mode", 10 } };
}
void SongCanvasRackPulser::DropdownUpdated(DropdownList* list, int oldVal, double time)
{
   if (list == mIntervalSelector)
   {
      TransportListenerInfo* transportListenerInfo = TheTransport->GetListenerInfo(this);
      if (transportListenerInfo != nullptr)
      {
         transportListenerInfo->mInterval = this->GetInterval();
         transportListenerInfo->mOffsetInfo = OffsetInfo(0, false);
      }
   }
}
void SongCanvasRackPulser::UpdateMode()
{
   if (mOnePulseMode)
   {
      SetColor(ofColor(40, 40, 0));
      SetColorOutline(ofColor(220, 220, 0));
      mIntervalSelector->SetShowing(false);
   }
   else
   {
      SetColor(ofColor::yellow);
      mIntervalSelector->SetShowing(true);
   }
}
void SongCanvasRackPulser::SaveState(FileStreamOut& out)
{
   SongCanvasRackElement::SaveState(out);
   out << mOnePulseMode;
   out << mPulserInterval;
}
void SongCanvasRackPulser::LoadState(FileStreamIn& in, int rev)
{
   SongCanvasRackElement::LoadState(in, rev);
   in >> mOnePulseMode;
   int v;
   in >> v;
   mPulserInterval = static_cast<NoteInterval>(v);
   UpdateMode();
}

void SongCanvasRackPulser::DrawRackGraphics()
{
   if (!mOnePulseMode)
   {
      mIntervalSelector->Draw();
      if (!mIntervalSelector->IsShowing())
      {
         ofPushStyle();

         ofSetColor(ofColor::white);
         std::string label = mIntervalSelector->GetLabel(mPulserInterval);

         float availStart = GetLeftReservedToTextEnd();
         float availEnd = mWidth - GetReservedRightWidth() - mIntervalSelector->GetRect(true).width;
         if (availEnd < availStart)
            availEnd = mWidth - 40.f;
         float centerX = (availStart + availEnd) / 2.0f;
         int x = (int)(centerX + GetStringWidth(label, 12) / 2.f);

         DrawTextNormal(label, x, mHeight / 2.0f + 4, 12);

         ofPopStyle();
      }
   }
   else
   {
      ofPushStyle();
      ofFill();
      ofSetColor(ofColor{ 200, 200, 0 });
      ofRect(0, 0, 4, mHeight, 0);
      ofPopStyle();
   }
}


/////////////
///Sampler///
/////////////

//Now in its own file --> SongCanvasRackSampler.cpp/h

////////////////////////
///MODULATOR ENVELOPE///
////////////////////////

SongCanvasRackModEnvelope::SongCanvasRackModEnvelope(const std::string& partName, SongCanvas* songCanvas)
: SongCanvasRackElement(partName, GetFlowGridElementType(), songCanvas)
{
   //TODO
}
void SongCanvasRackModEnvelope::SetupCanvasPart(SongCanvasNote* element)
{
   element->mCurrentColor = mCanvasLFOColor;
}
void SongCanvasRackModEnvelope::SaveState(FileStreamOut& out)
{
   SongCanvasRackElement::SaveState(out);
}
void SongCanvasRackModEnvelope::LoadState(FileStreamIn& in, int rev)
{
   SongCanvasRackElement::LoadState(in, rev);
}

/////////////////////
///MODULATOR CURVE///
/////////////////////


///////////
///Keyer///
///////////

//ArkyonVeil's note: Designed for being the note equivalent of the Pulser.
//However, due to considerable overlap with other note making modules,
//it's been relegated to unimplemented status.
//Ideally 'Keyer' could exist as a hook from other modules into SC's canvas. Design pending.

SongCanvasRackKeyer::SongCanvasRackKeyer(const std::string& partName, SongCanvas* songCanvas)
: SongCanvasRackElement(partName, GetFlowGridElementType(), songCanvas)
{
}
void SongCanvasRackKeyer::DrawRackGraphics()
{
}
void SongCanvasRackKeyer::SaveState(FileStreamOut& out)
{
   SongCanvasRackElement::SaveState(out);
}
void SongCanvasRackKeyer::LoadState(FileStreamIn& in, int rev)
{
   SongCanvasRackElement::LoadState(in, rev);
}
