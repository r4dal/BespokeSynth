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
//
//  Bespoke
//
//  Module assembled by ArkyonVeil on April/24 - June/24. Reheated in March/26
//
//         ██
//         ▓▓
// █▓      ██      ▓█
//   ▒█▒        ▒█▒
//        ████
//        ████
//   ▒█▒        ▒█▒
// █▓      ██      ▓█
//         ▓▓
//         ██
//

#include "SongCanvas.h"
#include "Looper.h"
#include "ModularSynth.h"
#include "Profiler.h"
#include "SongCanvasMixer.h"
#include "SongCanvasRackSampler.h"

#include <cstring>


std::array<ofColor, 2> SongCanvas::ESCarbonColours{
   ofColor(255, 255, 255),
   ofColor(0, 0, 0),
};
std::array<ofColor, 3> SongCanvas::ESRGBColours{
   ofColor(255, 0, 0),
   ofColor(0, 255, 0),
   ofColor(0, 255, 255)
};
std::array<ofColor, 6> SongCanvas::ESPrideColours{
   ofColor(255, 0, 0),
   ofColor(255, 165, 0),
   ofColor(255, 255, 0),
   ofColor(0, 255, 0),
   ofColor(0, 0, 255),
   ofColor(148, 0, 211)
};
std::array<ofColor, 4> SongCanvas::ESTransColours{
   ofColor(91, 207, 250),
   ofColor(245, 171, 182),
   ofColor(255, 255, 255),
   ofColor(245, 171, 182)
};

SongCanvas::SongCanvas()
{
   mRowColors.push_back(ofColor::black);
   seqLayers.reserve(MaxLayers + 1);
   mTransportPriority = kTransportPriorityVeryEarly;

   for (int i = 0; i < 5; i++)
   {
      layerBuffer.push_back(SongCanvasLayer{
      0,
      true,
      "layer" + ofToString(i) });
   }
}

SongCanvas::~SongCanvas()
{
   mCanvas->SetListener(nullptr);
   TheTransport->RemoveAudioPoller(this);
}

//Called when the module is deleted. The object stays around, so just stop everything that would keep calling it.
void SongCanvas::Exit()
{
   {
      ScopedMutex audioMutex(TheSynth->GetAudioMutex(), "SongCanvas rack");
      std::lock_guard lock(mAudioStateMutex);
      mActiveElements.clear();
      TheTransport->RemoveListener(this);
      for (auto* enabler : mEnablers)
         enabler->ReleaseFade(gTime);
      ReleaseLoopOffsets(gTime);
      mEnablers.clear();
      mFadeDragClip = nullptr;
      for (auto* rack : GetAllRackElements())
      {
         TheTransport->RemoveListener(rack);
         if (auto* sampler = dynamic_cast<SongCanvasRackSampler*>(rack))
            sampler->ClearStreams();
      }
   }
   IDrawableModule::Exit();
}

void SongCanvas::CreateUIControls()
{
   IDrawableModule::CreateUIControls();

   if (expertPanelEnabled)
      mStartCanvasXOffset = LayersListWidthSize + AdvancedConfigHSize;
   else
      mStartCanvasXOffset = LayersListWidthSize;

   //Default size.
   mWidth = 720;
   mHeight = 300;
   //Default measure count.
   mMeasureCount = 12;
   int cSize = mStandardMeasureSize * mDefaultMeasureSpawnAmount;
   mCanvas = new Canvas(this, mStartCanvasXOffset, mOffsetFromTopSpacing, cSize, layerBuffer.size() * StandardRowSize, mMeasureCount, 5, mMeasureCount * 4, &SongCanvasNote::Create);
   AddUIControl(mCanvas);
   mCanvas->SetListener(this);
   mCanvas->SetResizeWithoutSelecting(true);

   mCanvas->SetDragMode(Canvas::kDragBoth);
   mCanvas->SetNumVisibleRows(5);
   mCanvas->SetMajorColumnInterval(4);
   mCanvas->SetScrollZoomSpeed(5);
   mCanvas->SetElementPlacementHintSize(4);
   mCanvas->SetInvertDragSnapBehavior(true);
   mCanvas->mMinimumSnappingInterval = 64;
   mCanvas->SetAllowElementPlacement(false);
   mCanvas->mViewEnd = mMeasureCount;
   mCanvas->mLoopEnd = mMeasureCount;

   mCanvasTimeline = new CanvasTimeline(mCanvas, "loop region");
   mCanvasTimeline->SetCanvasYOffset(-25);
   mCanvasTimeline->SetClipHeight(8);
   mCanvasTimeline->SetBaseColour(ofColor(25, 25, 25));
   mCanvasTimeline->SetListener(this);
   //mCanvasTimeline->SetHighlightColour(ofColor(200, 0, 0));
   //mCanvasTimeline->SetCornerHighlightColour(ofColor(200, 0, 0));
   AddUIControl(mCanvasTimeline);

   mMainScrollbarHorizontal = new CanvasScrollbar(mCanvas, "scrollh", CanvasScrollbar::Style::kHorizontal);
   AddUIControl(mMainScrollbarHorizontal);

   mMeasureSlider = new FloatSlider(this, "measurebar", mStartCanvasXOffset, mOffsetFromTopSpacing - 16, mCanvas->GetWidth(), 15, &mTime, 0, 32);
   mMeasureSlider->SetNoHover(true);
   mMeasureSlider->SetCableTargetable(false); //TODO, this still isn't safe. These controls may still be targeted by self-created LFOs
   mMeasureSlider->SetTextAlpha(0);
   mMeasureSlider->SetVerticalPrecisionDrag(false); //The playhead has to stay under the cursor.
   mMeasureSlider->SetDoubleClickReset(false); //Quick clicks must not send the playhead to the start.

   mRackGrid = new FlowGrid(8, GetRackGridStartYOffset(), mCanvas->GetWidth() - 16 + GetCanvasStartXOffset(), 32, mFlowGridRows, this, this);
   mRackGrid->CreateUIControls(); //Needs to be called, or the IDrawableModule throws a fit later.

   mRackRenameTextBox = new TextEntry{ this, "rename", -500, -500, 7, &mRackRenameString };
   mRackRenameTextBox->SetRequireEnter(true);
   mRackRenameTextBox->SetFlexibleWidth(true);
   mRackRenameTextBox->SetCableTargetable(false);


   auto mgp = mRackGrid->GetPosition();

   mRackAddNewButton = new ClickButton(this, "add", mgp.x + mRackGrid->GetWidth(), mgp.y, ButtonDisplayStyle::kPlus);
   float bWidth;
   float bHeight;
   mRackAddNewButton->GetDimensions(bWidth, bHeight);
   mRackAddNewButton->SetPosition(mgp.x + mRackGrid->GetWidth() - bWidth * 1.5, mgp.y);
   mRackAddNewButton->SetDimensions(bWidth * 1.5, mRackGrid->GetHeight());
   mRackAddNewButton->SetIconAlignment(ButtonIconAlignment::kCenter);
   mRackAddNewButton->SetCableTargetable(false);

   mRackGrid->SetDimensions(mCanvas->GetWidth() - 16 + GetCanvasStartXOffset() - bWidth * 1.5f, FlowGridRowHeightSize);

   //HACK, but this is just to avoid having to do further changes to the dropdown element.
   //TL DR: Don't draw it, but send over the events with the button.
   mRackAddNewDropdown = new DropdownList(this, "", mgp.x + mRackGrid->GetWidth(), mgp.y, (int*)&mRackAddNewElementIndex);
   mRackAddNewDropdown->AddLabel("Enabler", enumEnabler);
   mRackAddNewDropdown->AddLabel("Pulser", enumPulser);
   mRackAddNewDropdown->AddLabel("Sampler", enumSample);
   mRackAddNewDropdown->SetCableTargetable(false);

   mRackElementRightClickDropdown = new DropdownList(this, "", -100, -100, (int*)&mRackElementRightClickIndex);
   mRackElementRightClickDropdown->SetCableTargetable(false);

   mLayerDropdownOptions = new DropdownList(this, "", -100, -100, (int*)&mLayerDropDownOptions);
   mLayerDropdownOptions->SetCableTargetable(false);

   mClipPitchDropdown = new DropdownList(this, "clip pitch", -100, -100, &mClipPitchSelection);
   mClipPitchDropdown->SetCableTargetable(false);

   mClipBarDropdown = new DropdownList(this, "clip loop bar", -100, -100, &mClipBarSelection);
   mClipBarDropdown->SetCableTargetable(false);

   int headerYOffset = 8;
   int mHeaderOffset = 4;
   mPlayPauseButton = new ClickButton{ this, "play/pause", mHeaderOffset, headerYOffset, ButtonDisplayStyle::kPlay };
   mHeaderOffset += mPlayPauseButton->GetRect(true).width + 2;
   mResetButton = new ClickButton{ this, "reset", mHeaderOffset, headerYOffset, ButtonDisplayStyle::kText };
   mHeaderOffset += mResetButton->GetRect(true).width + 2;
   mTransportSlider = new FloatSlider(this, "transport", mHeaderOffset, headerYOffset, 54, 15, &mTime, 0, 12);
   mTransportSlider->SetShowName(false);
   mTransportSlider->SetVerticalPrecisionDrag(false);
   mTransportSlider->SetDoubleClickReset(false);
   mHeaderOffset += mTransportSlider->GetRect(true).width;

   mHeaderOffset += 16;

   // int measureYOffset = mOffsetFromTopSpacing-16;
   mMeasureBaseTextbox = new TextEntry(this, "measure", mHeaderOffset, headerYOffset, 3, &mMeasureStart, 0, 999999);
   mMeasureBaseTextbox->DrawLabel(true);
   mMeasureBaseTextbox->SetRequireEnter(false);
   mMeasureBaseTextbox->SetCableTargetable(false);

   mHeaderOffset += mMeasureBaseTextbox->GetRect(true).width + 6;
   mMeasureCountTextbox = new TextEntry(this, "count", mHeaderOffset, headerYOffset, 3, &mMeasureCount, 0, 999999);
   mMeasureCountTextbox->DrawLabel(true);
   mMeasureCountTextbox->SetRequireEnter(false);
   mMeasureCountTextbox->SetCableTargetable(false);

   mMeasureEndTextbox = new TextEntry(this, "end", mHeaderOffset, headerYOffset, 3, &mMeasureEnd, 0, 999999);
   mMeasureEndTextbox->DrawLabel(true);
   mMeasureEndTextbox->SetRequireEnter(false);
   mMeasureEndTextbox->SetShowing(false);
   mMeasureEndTextbox->SetCableTargetable(false);

   mSyncButton = new ClickButton(this, "sync", 0, 0, ButtonDisplayStyle::kText);
   mOnFinalMeasureDropdown = new DropdownList(this, "on finish", 0, 0, &mOnEndMeasure);
   mOnFinalMeasureDropdown->DrawLabel(true);
   mOnFinalMeasureDropdown->SetCableTargetable(false);
   mLocalModeCheckbox = new Checkbox(this, "local", 0, 0, &mLocalMode);
   mLocalModeCheckbox->SetCableTargetable(false);

   mCanvasIntervalDropdown = new DropdownList(this, "canvas interval", 0, 0, &mCanvasIntervalInt);
   mCanvasIntervalDropdown->DrawLabel(false);
   mCanvasIntervalDropdown->AddLabel("1n", kInterval_1n);
   mCanvasIntervalDropdown->AddLabel("2n", kInterval_2n);
   mCanvasIntervalDropdown->AddLabel("4n", kInterval_4n);
   mCanvasIntervalDropdown->AddLabel("4nt", kInterval_4nt);
   mCanvasIntervalDropdown->AddLabel("8n", kInterval_8n);
   mCanvasIntervalDropdown->AddLabel("8nt", kInterval_8nt);
   mCanvasIntervalDropdown->AddLabel("16n", kInterval_16n);
   mCanvasIntervalDropdown->AddLabel("16nt", kInterval_16nt);
   mCanvasIntervalDropdown->AddLabel("32n", kInterval_32n);
   mCanvasIntervalDropdown->AddLabel("64n", kInterval_64n);
   mCanvasIntervalDropdown->SetCableTargetable(false);


   //Layers
   for (int i = 0; i < layerBuffer.size(); ++i)
   {
      AddNewLayer(i, layerBuffer[i]);
   }
   layerBuffer.clear();

   //


   //mCanvas->mViewEnd = mMeasureCount;
   //mLayerName[0]->SetNoHover(false);
}

//Module Container is set at this point, so we can continue our setup.
void SongCanvas::Init()
{
   IDrawableModule::Init();
   mTransportListenerInfo = TheTransport->AddListener(this, kInterval_64n, OffsetInfo(gBufferSizeMs, true), true);
   TheTransport->AddAudioPoller(this);

   //Parts
   int dPartIter = 1;
   for (int i = 0; i < 3; ++i)
   {
      AddNewRackPart(new SongCanvasRackEnabler("Part " + std::to_string(dPartIter), this), true);
      dPartIter++;
      IncrementInternalRackId();
   }
   UpdateEndMode();
   Resize(mWidth, mHeight);
}

void SongCanvas::ReloadHeader()
{
   int headerXOffset = 4;
   int headerYOffset = 8;

   if (!mResetButtonAlsoStops)
   {
      if (mLocalMode)
         mResetButton->SetLabel("replay");
      else
         mResetButton->SetLabel("reset");
   }
   else
   {
      mResetButton->SetLabel("stop");
   }

   mPlayPauseButton->SetPosition(headerXOffset, headerYOffset);
   headerXOffset += mPlayPauseButton->GetRect(true).width + 2;
   mResetButton->SetPosition(headerXOffset, headerYOffset);
   headerXOffset += mResetButton->GetRect(true).width + 2;
   mTransportSlider->SetPosition(headerXOffset, headerYOffset);
   headerXOffset += mTransportSlider->GetRect(true).width + 2;
   if (mLocalMode && mOnEndMeasure == enumOEMLoop)
   {
      mSyncButton->SetPosition(headerXOffset, headerYOffset);
      headerXOffset += mSyncButton->GetRect(true).width + 2;
      mSyncButton->SetShowing(true);
   }
   else
   {
      mSyncButton->SetShowing(false);
   }

   headerXOffset += 16;
   mHeaderSplitter1 = ofVec2f(headerXOffset + 2, headerYOffset);
   headerXOffset += 4;

   if (!mLocalMode)
   {
      mMeasureBaseTextbox->SetPosition(headerXOffset, headerYOffset);
      headerXOffset += mMeasureBaseTextbox->GetRect(true).width + 2;
      mMeasureBaseTextbox->SetShowing(true);
   }
   else
   {
      mMeasureBaseTextbox->SetShowing(false);
   }
   if (mWidth < GetHeaderSingleRowMinSpace())
   {
      headerXOffset = 4;
      headerYOffset = 28;
   }

   if (!mStartEndMeasureMode)
   {
      mMeasureCountTextbox->SetShowing(true);
      mMeasureEndTextbox->SetShowing(false);
      mMeasureCountTextbox->SetPosition(headerXOffset, headerYOffset);
      headerXOffset += mMeasureCountTextbox->GetRect(true).width + 8;
   }
   else
   {
      mMeasureEndTextbox->SetPosition(headerXOffset, headerYOffset);
      mMeasureCountTextbox->SetShowing(false);
      mMeasureEndTextbox->SetShowing(true);
      headerXOffset += mMeasureEndTextbox->GetRect(true).width + 8;
   }

   mCanvasIntervalDropdown->SetPosition(headerXOffset, headerYOffset);
   headerXOffset += mCanvasIntervalDropdown->GetRect(true).width + 8;
   headerXOffset += 8;
   mHeaderSplitter2 = ofVec2f(headerXOffset, headerYOffset);
   headerXOffset += 4;
   mOnFinalMeasureDropdown->SetPosition(headerXOffset, headerYOffset);
   mOnFinalMeasureDropdown->Clear();
   if (!mLocalMode)
      mOnFinalMeasureDropdown->AddLabel("continue", enumOEMContinue);

   mOnFinalMeasureDropdown->AddLabel("stop", enumOEMStop);
   mOnFinalMeasureDropdown->AddLabel("loop", enumOEMLoop);
   switch (mOnEndMeasure) //Probably a better way to do this, but can't be arsed.
   {
      case enumOEMContinue:
         mOnFinalMeasureDropdown->SetLabel("continue", enumOEMContinue);
         break;
      case enumOEMStop:
         mOnFinalMeasureDropdown->SetLabel("stop", enumOEMStop);
         break;
      case enumOEMLoop:
         mOnFinalMeasureDropdown->SetLabel("loop", enumOEMLoop);
         break;
   }
   mLocalModeCheckbox->SetPosition(mWidth - 47, 8);
}


ofColor SongCanvas::GetFancyStyleColour(EnumSongCanvasStyle style, float time)
{
   switch (style)
   {
      case ESRed:
         return ofColor::red;
      case ESPink:
         return ofColor(255, 0, 238);
      case ESYellow:
         return ofColor::yellow;
      case ESCyan:
         return ofColor::cyan;
      case ESGreen:
         return ofColor::green;
      case ESOrange:
         return ofColor::orange;
      case ESPurple:
         return ofColor::purple;
      case ESBlue:
         return ofColor::blue;
      case ESWhite:
         return ofColor::white;
      case ESBlack:
         return ofColor::black;
      case ESGlass:
         return ofColor(166, 237, 255, 150);
      case ESCarbon:
         return ofColor::arrayInterpolate(ESCarbonColours, mTime);
      case ESCheckerboard:
         if ((int)floor(time) % 2 == 0)
            return ofColor(255, 255, 255);
         return ofColor(0, 0, 0);
      case ESTransport:
         if ((int)floor(time) % 2 == 0)
            return ofColor::cyan;
         return ofColor(255, 0, 238);
      case ESRGB:
         return ofColor::arrayInterpolate(ESRGBColours, mTime * 2);
      case ESPride:
         return ofColor::arrayInterpolate(ESPrideColours, mTime * 2);
      case ESTrans:
         return ofColor::arrayInterpolate(ESTransColours, mTime);
      default:
         return ofColor::red;
   }
}

void SongCanvas::UpdateEndMode()
{
   if (mLocalMode)
   {
      if (mPreviousLocalEndMeasure == -1)
      {
         mOnEndMeasure = enumOEMLoop;
      }
      else
         mOnEndMeasure = mPreviousLocalEndMeasure;

      if (mOnEndMeasure == enumOEMLoop)
      {
         mSyncButton->SetEnabled(!mLocalSynced);
      }
   }
   else
   {
      mTransportSlider->SetLineColour(ofColor::red);
      mMeasureSlider->SetLineColour(ofColor::red);

      if (mPreviousGlobalEndMeasure == -1)
      {
         mOnEndMeasure = enumOEMContinue;
      }
      else
      {
         mOnEndMeasure = mPreviousGlobalEndMeasure;
      }
   }
}

void SongCanvas::DrawModule()
{
   if (Minimized() || IsVisible() == false)
      return;

   if (mFlagResizeAnimationNeeded)
   {
      Resize(mWidth, mHeight);
   }

   bool sortMixers = false;
   {
      std::lock_guard lock(mAudioStateMutex);
      sortMixers = mScheduleMixerSort;
      mScheduleMixerSort = false;
   }
   if (sortMixers)
   {
      SortMixers();
   }

   int startCanvasOffset;
   if (expertPanelEnabled)
      startCanvasOffset = LayersListWidthSize + AdvancedConfigHSize;
   else
      startCanvasOffset = LayersListWidthSize;

   ofPushStyle();
   ofFill();
   if (mLocalMode)
   {
      mTransportSlider->SetLineColour(GetFancyStyleColour(mLocalModeColor, mTime));
      mMeasureSlider->SetLineColour(GetFancyStyleColour(mLocalModeColor, mTime));
   }
   else
   {
      mTransportSlider->SetLineColour(GetFancyStyleColour(mGlobalModeColor, mTime));
      mMeasureSlider->SetLineColour(GetFancyStyleColour(mGlobalModeColor, mTime));
   }
   //Draw the canvas.


   for (int i = 0; i < mCanvas->GetNumVisibleRows(); ++i)
   {
      ofColor color = GetRowColor(i + mCanvas->GetRowOffset());
      if (seqLayers[i].enabled)
      {
         if (i % 2 == 0)
            color.a = 50;
         else
            color.a = 30;
      }
      else
      {
         color.a = 255;
      }
      ofSetColor(color);

      float boxHeight = (float(mCanvas->GetHeight()) / mCanvas->GetNumVisibleRows());
      float y = mCanvas->GetPosition(true).y + i * boxHeight;

      ofRect(mCanvas->GetPosition(true).x, y, mCanvas->GetWidth(), boxHeight);
   }

   float canvasFoot = GetCanvasYOffset() + mCanvas->GetHeight();


   //ofSetColor(ofColor::clear);


   mCanvas->Draw();
   for (auto i : mPostCanvasDrawRequests)
   {
      i->LateDraw();
   }
   mPostCanvasDrawRequests.clear();

   ofSetColor(ofColor(255, 255, 255));
   //DrawTextNormal("viewCompression: "+ofToString(viewCompression), mCanvas->GetRect(true).x+4, mCanvas->GetRect(true).y+16);
   //DrawTextNormal("canvasViewStart: "+ofToString(mCanvas->mViewStart), mCanvas->GetRect(true).x+4, mCanvas->GetRect(true).y+32);
   //DrawTextNormal("canvasViewEnd: "+ofToString(mCanvas->mViewEnd), mCanvas->GetRect(true).x+4, mCanvas->GetRect(true).y+48);
   //mCanvas->RescaleForZoom()

   ofColor softLineColor = ofColor{ 255, 255, 255, 20 };
   ofColor hardLineColor = ofColor{ 255, 255, 255, 50 };
   ofColor labelColor = ofColor{ 0, 0, 0, 130 };

   mMeasureSlider->SetDimensions(mCanvas->GetWidth() + 2, 15); //+2 fixes a very slight but annoying visual disconnect between it and the Canvas transport line.
   //In local mode the time is relative to the start of the canvas.
   const float timeAtCanvasStart = mLocalMode ? 0 : mMeasureStart;
   mMeasureSlider->SetExtents(timeAtCanvasStart + mCanvas->mViewStart, timeAtCanvasStart + mCanvas->mViewEnd);
   mTransportSlider->SetExtents(timeAtCanvasStart, timeAtCanvasStart + mMeasureCount);
   //DrawTextNormal("measure", 4, 8);
   mTransportSlider->Draw();
   mResetButton->Draw();
   mPlayPauseButton->Draw();
   mCanvasTimeline->Draw();
   mMeasureSlider->Draw();
   mLocalModeCheckbox->Draw();
   mOnFinalMeasureDropdown->Draw();
   mCanvasIntervalDropdown->Draw();
   if (mLocalMode && mOnEndMeasure == enumOEMLoop)
   {
      mSyncButton->Draw();
   }

   ofSetColor(ofColor(150, 150, 150));
   ofLine(mHeaderSplitter1.x - 8, mHeaderSplitter1.y, mHeaderSplitter1.x - 8, mHeaderSplitter1.y + 15);
   ofLine(mHeaderSplitter2.x - 8, mHeaderSplitter2.y, mHeaderSplitter2.x - 8, mHeaderSplitter2.y + 15);
   ofPopStyle();

   ofPushStyle();
   mMeasureBaseTextbox->Draw();
   if (!mStartEndMeasureMode)
      mMeasureCountTextbox->Draw();
   else
      mMeasureEndTextbox->Draw();

   if (TheSynth->IsAudioPaused() || (mLocalMode && mLocalStopped))
      mPlayPauseButton->SetDisplayStyle(ButtonDisplayStyle::kPlay);
   else
      mPlayPauseButton->SetDisplayStyle(ButtonDisplayStyle::kPause);

   if (mShowRealTime)
   {
      //Work in whole tenths of a second: formatting rounded floats printed values like 9.39999.
      const double tenthsPerMeasure = TheTransport->MsPerBar() / 100;
      const long long startTenths = std::llround(mMeasureStart * tenthsPerMeasure);
      long long endTenths = std::llround(mMeasureCount * tenthsPerMeasure);
      const long long currentTenths = std::llround(mTime * tenthsPerMeasure);

      auto formatTime = [](long long tenths, bool alwaysShowTenths)
      {
         std::string text;
         if (tenths < 0)
         {
            text = "-";
            tenths = -tenths;
         }
         if (tenths >= 600)
            text += ofToString(tenths / 600) + ":";
         text += ofToString(tenths % 600 / 10);
         if (alwaysShowTenths || tenths % 10 != 0)
            text += "." + ofToString(tenths % 10);
         return text;
      };

      std::string timeField;

      std::string std2;

      if (mStartEndMeasureMode && !mLocalMode)
      {
         endTenths += startTenths;
         std2 = "-";
      }
      else
      {
         std2 = "";
      }

      std::string strStartMeasure;
      if (!mLocalMode)
         strStartMeasure = "(" + formatTime(startTenths, false) + ")" + std2;
      std::string strMeasureCount = "(" + formatTime(endTenths, false) + ")";
      std::string strCurrentTime = " [" + formatTime(currentTenths, true) + "]";

      timeField = strStartMeasure + strMeasureCount + strCurrentTime;
      if (mWidth >= GetHeaderSingleRowMinSpace())
         DrawTextMonoRightJustify(timeField, mLocalModeCheckbox->GetRect(true).x - 4, mLocalModeCheckbox->GetRect(true).y + 13);
      else
         DrawTextMonoRightJustify(timeField, mWidth - 4, 41);
   }
   float drawPointOffset = startCanvasOffset;
   float measuresVisible = mCanvas->mViewEnd - mCanvas->mViewStart; //12 = (ex:default)number of measures visible, 0 = infinitely zoomed in
   float measureOffset = mCanvas->GetWidth() / mMeasureCount * (mMeasureCount / measuresVisible);
   double viewCompression = 48 / measureOffset; //1~ is about the intended value for measures being around 48px long.
   int viewCullMultiplier = MAX(1, floor(viewCompression - 0.2));
   drawPointOffset -= measureOffset * mCanvas->mViewStart;
   int iter = 0;

   //If too many measures are visible on screen. Start culling.
   if (viewCullMultiplier > 2)
      mCanvas->SetMinorColumnLineColor(ofColor::clear);
   else
   {
      mCanvas->SetMinorColumnLineColor(ofColor{ 50, 50, 50 });
   }

   if (viewCullMultiplier > 8)
   {
      mCanvas->SetMajorColumnLineColor(ofColor{ 50, 50, 50, 100 });
   }
   else
   {
      if (viewCullMultiplier > 2)
      {
         mCanvas->SetMajorColumnLineColor(ofColor{ 50, 50, 50 });
      }
      else
         mCanvas->SetMajorColumnLineColor(ofColor{ 180, 180, 180 });
   }
   mCanvas->SetMajorColumnInterval(4 * viewCullMultiplier);

   //Draw lines over the timeline, aligned with the canvas.
   while (drawPointOffset < mWidth)
   {
      if (drawPointOffset < startCanvasOffset)
      {
         iter++;
         drawPointOffset += measureOffset * viewCullMultiplier;
         continue;
      }
      if (iter % 4 == 0)
      {
         ofSetColor(hardLineColor);
      }
      else
      {
         ofSetColor(softLineColor);
      }

      ofLine(drawPointOffset, GetCanvasYOffset() - 16, drawPointOffset, GetCanvasYOffset());

      if (iter % 1 == 0)
      {
         ofSetColor(labelColor);

         int displayNum;
         if (!mLocalMode)
            displayNum = mMeasureStart + iter * viewCullMultiplier;
         else
            displayNum = iter * viewCullMultiplier;
         DrawTextNormal(ofToString(displayNum), drawPointOffset + 2, GetCanvasYOffset() - 2, 13);
      }
      drawPointOffset += measureOffset * viewCullMultiplier;
      iter++;
   }
   //Draw a subtle overlay over the slider if its hovered. For better feedback.
   if (mMeasureSliderHovered)
   {
      ofPushStyle();
      ofSetColor(255, 255, 255, 5);
      ofFill();
      ofRect(mMeasureSlider->GetRect(true));
      ofPopStyle();
   }

   //Now the timeline position line
   if (!mLocalMode)
      ofSetColor(GetFancyStyleColour(mGlobalModeColor, mTime));
   else
      ofSetColor(GetFancyStyleColour(mLocalModeColor, mTime));
   //Drawn from the same time as the slider head, with the same 1px inset the slider uses.
   float markerLinePos = startCanvasOffset + 1 + ofMap(mTime - timeAtCanvasStart, mCanvas->mViewStart, mCanvas->mViewEnd, 0, mCanvas->GetWidth());
   if (markerLinePos > startCanvasOffset && markerLinePos < mWidth)
      ofLine(markerLinePos, GetCanvasYOffset(), markerLinePos, canvasFoot);
   ofSetColor(ofColor::grey);
   mMainScrollbarHorizontal->Draw();
   ofPopStyle();

   ofPushStyle();
   int s = seqLayers.size();
   for (int i = 0; i < s; i++)
   {
      mLayerNameTextbox[i]->Draw();
      mLayerEnableCheckbox[i]->Draw();
      mLayerSettingsButton[i]->Draw();
   }
   DrawLayerDragging();
   DrawCutSelection();
   //Draw the rack
   if (mFlashRackStartTime > 0)
   {
      mRackGrid->SetBackgroundColour(255, 255, 255, CLAMP(40 + sin(ofGetGlobalTimeSeconds() * 12) * 30, 0, 255));
      if (mFlashRackStartTime + 1 < ofGetGlobalTimeSeconds())
      {
         mFlashRackStartTime = 0;
         mRackGrid->SetBackgroundColour(0, 0, 0, 75);
      }
   }
   mRackGrid->DrawModule();
   mRackAddNewButton->Draw();

   ofPopStyle();

   ofPushStyle();
   //Mixers
   {
      std::lock_guard lock(mAudioStateMutex);
      float offsetY = mHeight;
      float mixerPadding = GetMixerSpaceAvailable();
      float startOffset = mMixerStartingXOffset * 0.2f + mMixerStartingXOffset * 0.8f * GetMixerCompression();
      for (int i = 0; i < mMixers.size(); ++i)
      {
         float mMixerXPos = startOffset + i * mixerPadding;
         if (mMixers[i] == mMixerControlsSelected)
         {
            mSelectedMixerX = mMixerXPos;
         }
         mMixers[i]->Draw(mMixerXPos, offsetY);
      }
   }
   ofPopStyle();


   float prog = RescaleAnimationSpeedDelta();
   mDeltaAnimSpeedMultiplier = 1;
   if (mMixerControlsDrawHeight != mMixerControlsDrawHeightTarget)
   {
      mDeltaAnimSpeedMultiplier = 4;
      if (mMixerControlsDrawHeight > mMixerControlsDrawHeightTarget)
         mMixerControlsDrawHeight = MAX(mMixerControlsDrawHeightTarget, mMixerControlsDrawHeight - prog);
      else
         mMixerControlsDrawHeight = MIN(mMixerControlsDrawHeightTarget, mMixerControlsDrawHeight + prog);
   }
   if (mMixerControlsDrawHeight > 0)
   {
      ofPushStyle();

      //Draw the controls background.
      ofSetColor(0, 0, 0, 75);
      ofFill();

      float controlXOffset = mSelectedMixerX - kMixerControlsWidth / 2;
      controlXOffset = CLAMP(controlXOffset, mMixerControlsEdgeMin, mWidth - mMixerControlsEdgeMin - kMixerControlsWidth);

      float controlYOffset = mHeight - mBottomOffsetSize + 12;
      ofRect(controlXOffset, controlYOffset, kMixerControlsWidth, mMixerControlsDrawHeight);

      ofSetColor(255, 255, 255, 80);
      ofNoFill();
      ofRect(controlXOffset, controlYOffset, kMixerControlsWidth, mMixerControlsDrawHeight);

      float triBaseX = mSelectedMixerX;
      float triBaseY = controlYOffset + mMixerControlsDrawHeight + 1;
      ofFill();
      ofSetColor(255, 255, 255, 200);
      ofTriangle(triBaseX - 4, triBaseY, triBaseX + 4, triBaseY, triBaseX, triBaseY + 8);

      if (mMixerControlsDrawHeightTarget == mMixerControlsDrawHeight)
      {
         std::lock_guard lock(mAudioStateMutex);
         if (GetSelectedMixer() != nullptr)
            GetSelectedMixer()->DrawMixerControls(controlXOffset, controlYOffset);
      }

      ofPopStyle();
   }
   //If dragging, we'll draw some graphics to help guide the user.
   if (TheSynth->GetHeldSample())
   {
      ofPushStyle();
      ofFill();
      float hintH = 22;
      ofSetColor(0, 0, 0, 30);
      float hintX, hintY;
      hintX = mRackGrid->GetPosition().x + mRackGrid->GetWidth();
      hintY = mRackGrid->GetPosition().y + mRackGrid->GetHeight() - hintH;
      std::string hintMessage = "drop a sample here...";
      float msgSize = GetStringWidth(hintMessage, 10) + 10;
      ofRect(hintX - msgSize, hintY, msgSize, hintH);

      ofSetColor(230, 230, 230);
      DrawTextRightJustify(hintMessage, hintX - 2, hintY + 15, 10);

      ofPopStyle();
   }

   //DEBUG TEXT, UNCOMMENT FOR ENLIGHTENMENT

   auto canvasRect = mCanvas->GetRect(true);
   std::string dText;
   //dText += "int size: " + ofToString(sizeof(int)*8) + "\n"; 32 bits
   //dText += "float size: " + ofToString(sizeof(float)*8) + "\n"; 32 bits
   //dText += "double size: " + ofToString(sizeof(double)*8) + "\n"; 64 bits
   //dText += "long size: " + ofToString(sizeof(long)*8) + "\n"; 32 bits... <>P
   //dText += "long long size: " + ofToString(sizeof(long long)*8) + "\n"; 64 bits
   // dText += "mWidth: " + ofToString(mWidth) + "\n";
   //dText += "mHeight: " + ofToString(mHeight) + "\n";
   //dText += "GlobalTime: " + ofToString(ofGetGlobalTime()) + "\n";
   //dText += "gTime: " + ofToString(gTime) + "\n";
   DrawTextNormal(dText, canvasRect.x + 4, canvasRect.y + 10);
}
void SongCanvas::CanvasUpdated(Canvas* canvas)
{
   std::lock_guard lock(mAudioStateMutex);
   if (mCanvas == canvas)
   {
      auto elms = mCanvas->GetElements();

      mAudioNotes.clear();
      for (auto* element : elms)
         mAudioNotes.push_back(dynamic_cast<SongCanvasNote*>(element));
   }
}
void SongCanvas::FeatureResize(int extraW, int extraH)
{
   float w = mWidth;
   float h = mHeight;
   Resize(w + extraW, h + extraH);
}
int SongCanvas::GetElementFactoryArgs()
{
   if (GetSelectedRackPart())
   {
      return GetSelectedRackPart()->GetRackNoteFactoryArgs();
   }
   return 0;
}
void SongCanvas::Resize(float w, float h)
{
   int xEndRackSpacing = 46;
   float getModuleMinWidth = MAX(300, 8 + mRackGrid->GetMinWidth() + xEndRackSpacing);

   w = MAX(w, getModuleMinWidth);
   h = MAX(h, GetModuleMinHeight());
   /*
   if (TheSynth->GetResizingModule() == this)
   {
   }*/
   mUserPreferredWidth = w;
   mUserPreferredHeight = h;

   if (mMeasureSize == 0)
   {
      mMeasureSize = (w - mStartCanvasXOffset) / mMeasureCount;
   }

   //When the measure count follows the width, snap to whole measures.
   //Otherwise measures stretch to fit, and a loaded size has to be restored exactly.
   if (mAutoScaleMeasureCount && !mReloadMeasureLoadFlag)
   {
      int multiple = std::ceil((w - mStartCanvasXOffset) / mMeasureSize - kMeasureSnapTolerance);
      w = mStartCanvasXOffset + multiple * mMeasureSize;
   }
   mWidth = w;
   mHeight = h;

   //int bottomSpacing = 96;

   float prog = RescaleAnimationSpeedDelta();
   if (mBottomOffsetSize == mBottomOffsetTarget)
   {
      mFlagResizeAnimationNeeded = false;
   }
   else
   {
      mFlagResizeAnimationNeeded = true;

      if (mBottomOffsetSize < mBottomOffsetTarget)
      {
         mBottomOffsetSize = MIN(mBottomOffsetTarget, mBottomOffsetSize + prog);
      }
      else
      {
         mBottomOffsetSize = MAX(mBottomOffsetTarget, mBottomOffsetSize - prog);
      }
   }

   float canvasHeight = h - (mBottomOffsetSize + GetCanvasYOffset() + mRackGrid->GetHeight());
   mCanvas->SetPosition(GetCanvasStartXOffset(), GetCanvasYOffset());
   mMeasureSlider->SetPosition(GetCanvasStartXOffset(), GetCanvasYOffset() - 16);
   mCanvas->SetDimensions(w - mStartCanvasXOffset, canvasHeight);
   ReloadMeasures(false);
   //Layers <>V
   for (int i = 0; i < seqLayers.size(); ++i)
   {
      float layerPosSpacing = mCanvas->GetHeight() / static_cast<float>(seqLayers.size());
      float midCentering = (layerPosSpacing - kLayerControlHeight) / 2;
      mLayerNameTextbox[i]->SetPosition(28 + LayerMarginWidth, GetCanvasYOffset() + midCentering + i * layerPosSpacing);
      mLayerEnableCheckbox[i]->SetPosition(mStartCanvasXOffset - 13, GetCanvasYOffset() + midCentering + i * layerPosSpacing);
      mLayerSettingsButton[i]->SetPosition(4 + LayerMarginWidth, GetCanvasYOffset() + midCentering + i * layerPosSpacing);
   }


   mRackGrid->SetPosition(8, GetRackGridStartYOffset());
   mRackGrid->SetDimensions(mWidth - xEndRackSpacing);
   mRackAddNewButton->SetPosition(8 + mWidth - xEndRackSpacing, GetRackGridStartYOffset());
   mRackAddNewButton->SetDimensions(28, mRackGrid->GetHeight());

   //Mixers!

   {
      std::lock_guard lock(mAudioStateMutex);
      mMixerDrawCompression = mMixers.empty() ? 1.0f : MIN(1.0f, (mWidth - mMixerStartingXOffset * 2) / (mMixers.size() * kMixerPreferredWidth));
   }


   ReloadHeader();
}

void SongCanvas::AddNewLayer(int index, SongCanvasLayer layer)
{
   std::lock_guard lock(mAudioStateMutex);
   seqLayers.push_back(layer);
   int layerCount = seqLayers.size();
   int lIndex = layerCount - 1;
   mCanvas->SetNumRows(layerCount);
   mCanvas->SetNumVisibleRows(layerCount);

   float layerPosSpacing = mCanvas->GetHeight() / static_cast<float>(layerCount);
   float midCentering = (layerPosSpacing - kLayerControlHeight) / 2;

   mLayerNameTextbox[lIndex] = new TextEntry(this, ("layer" + std::to_string(lIndex)).c_str(), 28 + LayerMarginWidth, GetCanvasYOffset() + midCentering + lIndex * layerPosSpacing, 12, &seqLayers[lIndex].layerName);
   mLayerNameTextbox[lIndex]->SetCableTargetable(false);
   mLayerEnableCheckbox[lIndex] = new Checkbox(this, ("checkbox" + std::to_string(lIndex)).c_str(), mStartCanvasXOffset - 8, GetCanvasYOffset() + midCentering + lIndex * layerPosSpacing, &seqLayers[lIndex].enabled);
   mLayerEnableCheckbox[lIndex]->SetDisplayText(false);
   mLayerSettingsButton[lIndex] = new ClickButton(this, ("setting" + std::to_string(lIndex)).c_str(), mStartCanvasXOffset - 28, GetCanvasYOffset() + midCentering + lIndex * layerPosSpacing, ButtonDisplayStyle::kHamburger);
   mLayerSettingsButton[lIndex]->SetCableTargetable(false);
   //mCanvas->SetRowColor(i,ofColor::clear)
   MoveLayerTo(lIndex, index);
}
void SongCanvas::DeleteLayer(int index)
{
   ScopedMutex audioMutex(TheSynth->GetAudioMutex(), "SongCanvas rack");
   std::lock_guard lock(mAudioStateMutex);
   if (seqLayers[index].soloed)
      RestoreLayersAfterSolo();
   int lIdx = seqLayers.size() - 1;
   MoveLayerTo(index, lIdx);

   mLayerNameTextbox[lIdx]->RemoveFromOwner();
   mLayerEnableCheckbox[lIdx]->RemoveFromOwner();
   mLayerSettingsButton[lIdx]->RemoveFromOwner();

   auto layerEl = GetAllCanvasElementsOfLayer(lIdx);
   for (int i = 0; i < layerEl.size(); ++i)
   {
      mCanvas->RemoveElement(layerEl[i]);
   }

   seqLayers.pop_back();

   mCanvas->SetNumRows(seqLayers.size());
   mCanvas->SetNumVisibleRows(seqLayers.size());
}
void SongCanvas::MoveLayerTo(int oldIndex, int newIndex)
{
   std::lock_guard lock(mAudioStateMutex);
   int idx = oldIndex;
   while (idx != newIndex)
   {
      if (idx > newIndex)
      {
         auto oL = GetAllCanvasElementsOfLayer(idx - 1);
         auto cL = GetAllCanvasElementsOfLayer(idx);

         for (int i = 0; i < oL.size(); ++i)
         {
            oL[i]->mRow = idx;
         }

         for (int i = 0; i < cL.size(); ++i)
         {
            cL[i]->mRow = idx - 1;
         }

         auto oA = seqLayers[idx - 1];
         auto cA = seqLayers[idx];

         seqLayers[idx - 1] = cA;
         seqLayers[idx] = oA;
         idx--;
      }
      else
      {
         auto oL = GetAllCanvasElementsOfLayer(idx + 1);
         auto cL = GetAllCanvasElementsOfLayer(idx);

         for (int i = 0; i < oL.size(); ++i)
         {
            oL[i]->mRow = idx;
         }

         for (int i = 0; i < cL.size(); ++i)
         {
            cL[i]->mRow = idx + 1;
         }

         auto oA = seqLayers[idx + 1];
         auto cA = seqLayers[idx];

         seqLayers[idx + 1] = cA;
         seqLayers[idx] = oA;
         idx++;
      }
   }
}

bool SongCanvas::IsCanvasElementActive(SongCanvasNote* element) const
{
   std::lock_guard lock(mAudioStateMutex);
   for (auto mActiveElement : mActiveElements)
   {
      if (mActiveElement == element)
         return true;
   }
   return false;
}

void SongCanvas::TextEntryComplete(TextEntry* entry)
{
   if (entry == mRackRenameTextBox)
   {
      auto part = mCurrentElementBeingRenamed;
      if (part == nullptr)
         return;
      part->SetPartName(mRackRenameTextBox->GetText());
      SetRackElementRenameState(part, false);
      mRackRenameTextBox->SetPosition(-500, -500);
      mRackRenameTextBox->CheckHover(-500, -500);
   }
   if (entry == mMeasureBaseTextbox || entry == mMeasureCountTextbox || entry == mMeasureEndTextbox)
   {
      //Overrides any auto-scaling that may occur.
      ReloadMeasures(true);
   }
}
void SongCanvas::ReloadMeasures(bool overrideAutoFit)
{
   float oldViewEnd = mCanvas->mViewEnd;
   float oldMeasureCount = mCanvas->GetLength();
   bool loopMaxed = 0 == mCanvas->mLoopStart && mCanvas->GetLength() == mCanvas->mLoopEnd;
   if (mMeasureSize <= 0)
   {
      mMeasureSize = mStandardMeasureSize;
   }
   if (mStartEndMeasureMode)
   {
      mMeasureEnd = MAX(mMeasureStart + 1, mMeasureEnd);
      mMeasureCount = mMeasureEnd - mMeasureStart;
   }

   if (mReloadMeasureLoadFlag)
   {
      mReloadMeasureLoadFlag = false;
      mMeasureSize = mCanvas->GetWidth() / static_cast<float>(mMeasureCount);
   }
   if (mAutoScaleMeasureCount && !overrideAutoFit)
   {
      mMeasureCount = ceil(mCanvas->GetWidth() / mMeasureSize - kMeasureSnapTolerance);
      mMeasureCount = MAX(1, mMeasureCount);
   }
   else
   {
      mMeasureCount = MAX(1, mMeasureCount); //Cannot hold less than one measure. Stuff is likely to break otherwise.
   }
   if (mStartEndMeasureMode) //Since measure count probably changed by this point, we ought to sync it again.
   {
      mMeasureEnd = mMeasureStart + mMeasureCount;
   }
   //While auto scaling, the measure size stays put so that repeated layouts don't make the module creep wider.
   if (!mAutoScaleMeasureCount || overrideAutoFit)
      mMeasureSize = mCanvas->GetWidth() / static_cast<float>(mMeasureCount);
   mCanvas->SetLength(mMeasureCount); //This line is responsible for an untold amount of misery.
   if (mAlteredIntervalFlag)
   {
      mCanvas->RescaleNumCols(TheTransport->CountInStandardMeasure(mCanvasInterval) * mMeasureCount);
      mAlteredIntervalFlag = false;
   }
   else
   {
      mCanvas->SetNumCols(TheTransport->CountInStandardMeasure(mCanvasInterval) * mMeasureCount);
   }
   float oldViewDiff = mCanvas->mViewEnd - mCanvas->mViewStart;
   if (mAutoScaleMeasureCount && !overrideAutoFit)
   {
      mCanvas->mViewEnd = MIN(mMeasureCount, oldViewEnd * mMeasureCount / oldMeasureCount);
   }
   else
   {
      mCanvas->mViewEnd = MIN(mMeasureCount, mCanvas->mViewEnd);
   }
   //Keep the viewport in bounds.
   if (mCanvas->mViewStart >= mCanvas->mViewEnd)
   {
      mCanvas->mViewStart = MAX(0, mCanvas->mViewEnd - oldViewDiff);
   }

   mPartCanvasDirty = true;
   if (loopMaxed)
   { //If its already maxed, we sync it.
      mCanvas->mLoopStart = 0;
      mCanvas->mLoopEnd = mCanvas->GetLength();
   }
   else //Otherwise just ensure it's within bounds
   {
      mCanvas->mLoopEnd = MIN(mCanvas->GetLength(), mCanvas->mLoopEnd);
      if (mCanvas->mLoopStart >= mCanvas->mLoopEnd) //If its too small reset.
      {
         mCanvas->mLoopStart = 0;
         mCanvas->mLoopEnd = mCanvas->GetLength();
      }
      UserUpdatedCanvasTimeline(mCanvas->mLoopStart, mCanvas->mLoopEnd);
   }
   mCanvas->SetElementPlacementHintSize(mCanvas->GetNumCols() / mMeasureCount);
   mTransportSlider->SetExtents(mMeasureStart, mMeasureStart + mMeasureCount);
   mMeasureSlider->SetExtents(mMeasureStart, mMeasureStart + mMeasureCount);
   mMeasureCountTextbox->UpdateDisplayString();
}

void SongCanvas::FloatSliderUpdated(FloatSlider* slider, float oldVal, double time)
{
   if (!mLocalMode)
   {
      if (slider == mMeasureSlider || slider == mTransportSlider)
      {
         std::lock_guard lock(mAudioStateMutex);
         //A loop jump may already be queued, which would pull the playhead back.
         TheTransport->CancelQueuedMeasure();
         mLoopQueued = false;
         TheTransport->SetMeasureTime(mTime);
      }
   }
   else
   {
      if (slider == mMeasureSlider || slider == mTransportSlider)
      {
         if (mLocalSynced && mOnEndMeasure == enumOEMLoop)
         {
            mLocalSynced = false;
            mSyncButton->SetEnabled(true);
         }
      }
   }
}

void SongCanvas::DropdownUpdated(DropdownList* list, int oldVal, double time)
{
   if (list == mClipBarDropdown)
   {
      std::lock_guard lock(mAudioStateMutex);
      if (mClipBarSelection == kMuteOption)
      {
         ToggleClipMute(mClipBarTarget);
      }
      else if (mClipBarTarget != nullptr)
      {
         std::vector<Looper*> loopers;
         for (auto* note : GetClipBarClips(mClipBarTarget))
         {
            GetClipLoopers(note, loopers);
            if (!loopers.empty())
               note->mLoopStartBar = mClipBarSelection;
         }
      }
      return;
   }
   if (list == mClipPitchDropdown)
   {
      auto* clip = dynamic_cast<SongCanvasNoteSampler*>(mClipPitchTarget);
      if (clip == nullptr)
         return;
      if (mClipPitchSelection == kMuteOption)
      {
         ToggleClipMute(clip);
         return;
      }
      if (auto* sampler = dynamic_cast<SongCanvasRackSampler*>(clip->GetRackElement()))
         sampler->SetClipPitch(clip, mClipPitchSelection);
      return;
   }
   if (list == mRackAddNewDropdown)
   {
      std::string newPartName = "Part " + std::to_string(mPartNameCount);
      mPartNameCount++;
      switch (mRackAddNewElementIndex)
      {
         case enumEnabler:
            AddNewRackPart(new SongCanvasRackEnabler(newPartName, this), true);
            break;
         case enumPulser:
            AddNewRackPart(new SongCanvasRackPulser(newPartName, this), true);
            break;
         case enumModulator: break;
         case enumSample:
            AddNewRackPart(new SongCanvasRackSampler(newPartName, this), true);
            break;
         case enumKeyer:
            break;
         default:;
      }
      IncrementInternalRackId();
      return;
   }
   if (list == mRackElementRightClickDropdown)
   {
      ProcessRackElementRightClickDropdown(list);
      return;
   }
   if (list == mLayerDropdownOptions)
   {
      int idx = mLayerDropdownOptionButtonIndex;
      if (mLayerDropDownOptions == LayerDropDownOptions::enumLDPDelete)
      {
         DeleteLayer(idx);
         FeatureResize(0, 0); //The remaining layers are taller now: move their controls.
      }
      else if (mLayerDropDownOptions == LayerDropDownOptions::enumLDPAddNewLayerBelow)
      {
         AddNewLayer(idx + 1, SongCanvasLayer{
                              0,
                              true,
                              "layer" + ofToString(seqLayers.size()) });
         FeatureResize(0, mCanvas->GetHeight() / seqLayers.size());
      }
   }
   if (list == mOnFinalMeasureDropdown)
   {
      if (mLocalMode)
      {
         mPreviousLocalEndMeasure = mOnFinalMeasureDropdown->GetValue();
      }
      else
      {
         mPreviousGlobalEndMeasure = mOnFinalMeasureDropdown->GetValue();
      }
      ReloadHeader();
      return;
   }
   if (list == mCanvasIntervalDropdown)
   {
      mCanvasInterval = (NoteInterval)mCanvasIntervalInt;
      mAlteredIntervalFlag = true;
      ReloadMeasures(false);
      return;
   }
}

void SongCanvas::ButtonClicked(ClickButton* button, double time)
{
   if (button == mPlayPauseButton)
   {
      if (!mLocalMode)
      {
         TheSynth->SetAudioPaused(!TheSynth->IsAudioPaused());
      }
      else
      {
         mLocalStopped = !mLocalStopped;
      }
      return;
   }
   if (button == mResetButton)
   {
      if (!mLocalMode)
      {
         if (TheSynth->IsAudioPaused() || mResetButtonAlsoStops)
         {
            //Nothing will be playing: move right away, so nothing is heard from the old position on resume.
            std::lock_guard lock(mAudioStateMutex);
            TheTransport->CancelQueuedMeasure();
            mTime = mMeasureStart + mCanvas->mLoopStart;
            TheTransport->SetMeasureTime(mTime);
            mLoopQueued = false;
         }
         else
         {
            mResetNextBuffer = true;
         }

         //TheTransport->SetMeasureTime(mCanvas->mLoopStart);

         if (mResetButtonAlsoStops)
         {
            TheSynth->SetAudioPaused(!TheSynth->IsAudioPaused());
         }
      }
      else
      {
         mLocalStopped = false;
         mTime = mCanvas->mLoopStart;
         mLocalSynced = false;
         mSyncButton->SetEnabled(true);
         if (mResetButtonAlsoStops)
         {
            mLocalStopped = true;
         }
      }

      return;
   }
   if (button == mRackAddNewButton)
   {
      auto rp = mRackAddNewButton->GetPosition(true);
      mRackAddNewDropdown->SetPosition(rp.x, rp.y);
      mRackAddNewDropdown->OnClicked(1, 1, false);
      mRackAddNewDropdown->SetPosition(-2000, -2000);
      //DropdownClicked(mRackAddNewDropdown);
      return;
   }
   if (button == mSyncButton)
   {
      mLocalSynced = true;
      mSyncButton->SetEnabled(false);
      return;
   }
   //All this pointless iteration may result in a tiny bit of lag.
   for (int i = 0; i < seqLayers.size(); ++i)
   {
      if (button == mLayerSettingsButton[i])
      {
         mLayerDropdownOptionButtonIndex = i;
         mLayerDropdownOptions->Clear();
         if (seqLayers.size() + 1 < MaxLayers)
            mLayerDropdownOptions->AddLabel("Add new layer", LayerDropDownOptions::enumLDPAddNewLayerBelow);

         if (seqLayers.size() > 1)
         {
            mLayerDropdownOptions->AddLabel("---", LayerDropDownOptions::enumLDPNothing); //Spacer, makes it a little harder to butter finger deleting a layer full of content.
            mLayerDropdownOptions->AddLabel("Delete", LayerDropDownOptions::enumLDPDelete);
         }

         auto rp = mLayerSettingsButton[i]->GetPosition(true);
         mLayerDropdownOptions->SetPosition(rp.x, rp.y);
         mLayerDropdownOptions->OnClicked(1, 1, false);
         mLayerDropdownOptions->SetPosition(-2000, -2000);
         return;
      }
   }
   for (int i = 0; i < mRackGrid->GetAllElements().size(); ++i)
   {
      auto e = dynamic_cast<SongCanvasRackElement*>(mRackGrid->GetAllElements()[i]);
      e->ButtonClicked(button, time);
   }
}
//Alt-clicking a layer's checkbox plays it alone, and doing it again puts the layers back as they were.
void SongCanvas::ToggleLayerSolo(int index)
{
   std::lock_guard lock(mAudioStateMutex);
   //The click has already flipped the checkbox.
   seqLayers[index].enabled = !seqLayers[index].enabled;
   if (seqLayers[index].soloed)
   {
      RestoreLayersAfterSolo();
      return;
   }

   bool alreadySoloing = false;
   for (const auto& layer : seqLayers)
      alreadySoloing = alreadySoloing || layer.soloed;
   for (int i = 0; i < static_cast<int>(seqLayers.size()); ++i)
   {
      if (!alreadySoloing)
         seqLayers[i].enabledBeforeSolo = seqLayers[i].enabled;
      seqLayers[i].soloed = i == index;
      seqLayers[i].enabled = i == index;
   }
}

void SongCanvas::RestoreLayersAfterSolo()
{
   for (auto& layer : seqLayers)
   {
      layer.enabled = layer.enabledBeforeSolo;
      layer.soloed = false;
   }
}

void SongCanvas::CheckboxUpdated(Checkbox* checkbox, double time)
{
   for (int i = 0; i < static_cast<int>(seqLayers.size()); ++i)
   {
      if (checkbox != mLayerEnableCheckbox[i])
         continue;
      if (GetKeyModifiers() == kModifier_Alt)
      {
         ToggleLayerSolo(i);
      }
      else
      {
         //Changing layers by hand keeps them that way.
         for (auto& layer : seqLayers)
            layer.soloed = false;
      }
      return;
   }
   if (checkbox == mLocalModeCheckbox)
   {
      UpdateEndMode();
      Resize(mWidth, mHeight);
   }
}
//Clicks on the canvas go straight to it, without passing through the module's OnClicked.
bool SongCanvas::CanvasPressed(Canvas* canvas, float x, float y)
{
   if (canvas != mCanvas)
      return false;
   const auto canvasPos = mCanvas->GetPosition(true);
   const float moduleX = canvasPos.x + x;
   const float moduleY = canvasPos.y + y;

   //Dragging across a selected clip with Ctrl held removes that part. Resizing from an edge works as usual,
   //and the canvas handles other clips: a Ctrl click selects them.
   mCutClip = IsCutModifierHeld() && !IsOnResizeEdge(moduleX, moduleY) ? GetClipAt(moduleX, moduleY) : nullptr;
   if (mCutClip != nullptr && !mCutClip->GetHighlighted())
      mCutClip = nullptr;
   if (mCutClip != nullptr)
   {
      mCutPressX = moduleX;
      mCutDragX = moduleX;
      CanvasElementClicked(mCutClip);
      return true;
   }

   if (IsCutModifierHeld()) //Anything else done with Ctrl is left to the canvas.
      return false;

   //Fade handles sit on top of clips, which would otherwise get dragged.
   mFadeDragClip = GetFadeHandleAt(moduleX, moduleY, mDraggingFadeIn, mDraggingFadeHandle);
   return mFadeDragClip != nullptr;
}

void SongCanvas::OnClicked(float x, float y, bool right)
{
   IDrawableModule::OnClicked(x, y, right);

   const int grabbedLayer = right ? -1 : GetGrabbableLayerAt(x, y);
   if (grabbedLayer != -1)
   {
      mDraggedLayer = grabbedLayer;
      mLayerDropIndex = mDraggedLayer;
      mLayerDragY = y;
      return;
   }

   mRackGrid->OnClicked(x, y, right);

   //If there's mixers we may have to count on moving events over them.
   std::lock_guard lock(mAudioStateMutex);
   if (!mMixers.empty())
   {
      float offsetY = mHeight;
      float mixerPadding = GetMixerSpaceAvailable();
      for (int i = 0; i < mMixers.size(); ++i)
      {
         float mX = x - mMixerStartingXOffset - i * mixerPadding;
         float mY = y - offsetY;
         mMixers[i]->MouseClick(mX, mY, right);
      }
   }
}

bool SongCanvas::MouseMoved(float x, float y)
{
   SetMixerIdHighlight(-1);
   IDrawableModule::MouseMoved(x, y);

   mMeasureSliderHovered = mMeasureSlider->GetRect(true).contains(x, y);

   mRackGrid->MouseMoved(x, y);

   if (mFadeDragClip != nullptr)
      DragFadeHandle(x, y);
   if (mCutClip != nullptr)
      mCutDragX = x;

   mHoveredLayer = GetGrabbableLayerAt(x, y);
   if (mDraggedLayer != -1)
   {
      mLayerDropIndex = GetLayerAt(y);
      mLayerDragY = y;
   }
   /* Uncomment this to easily check mixer compression
    * Press Shift and move your mouse around, it's handy!*/
   if (x >= 0 && x < mWidth && y >= 0 && y < mHeight)
   {
      if (GetKeyModifiers() & kModifier_Shift)
      {
         mMixerDrawCompression = (x * 2.0f) / mWidth;
         mMixerDrawCompression = MIN(1, mMixerDrawCompression);
         mFlagResizeAnimationNeeded = true;
      }
   }

   //If there's mixers we may have to count on moving events over them.

   std::lock_guard lock(mAudioStateMutex);
   float offsetY = mHeight;
   float mixerPadding = GetMixerSpaceAvailable();
   for (int i = 0; i < mMixers.size(); ++i)
   {
      float mX = x - mMixerStartingXOffset - i * mixerPadding;
      float mY = y - offsetY;
      mMixers[i]->MouseMove(mX, mY);
   }

   return false;
}

void SongCanvas::MouseReleased()
{
   IDrawableModule::MouseReleased();
   mRackGrid->MouseReleased();
   mFadeDragClip = nullptr;
   if (mCutClip != nullptr)
   {
      //Ctrl is only needed to start: letting go of it just before the mouse button must not lose the cut.
      //Dragging back to where it started cancels.
      double from, to;
      if (GetCutRange(from, to))
         CutSelectedRange();
      else if (IsCutModifierHeld())
         mCanvas->SelectElement(mCutClip); //Without a drag this is a Ctrl click, which unselects the clip.
      mCutClip = nullptr;
   }

   if (mDraggedLayer != -1)
   {
      if (mLayerDropIndex != mDraggedLayer)
         MoveLayerTo(mDraggedLayer, mLayerDropIndex);
      mDraggedLayer = -1;
      mLayerDropIndex = -1;
   }
}

int SongCanvas::GetLayerAt(float y) const
{
   const int layerCount = static_cast<int>(seqLayers.size());
   const float layerHeight = mCanvas->GetHeight() / layerCount;
   const int layer = static_cast<int>(std::floor((y - mCanvas->GetPosition(true).y) / layerHeight));
   return CLAMP(layer, 0, layerCount - 1);
}

int SongCanvas::GetGrabbableLayerAt(float x, float y) const
{
   const float top = mCanvas->GetPosition(true).y;
   if (x < 0 || x >= GetCanvasStartXOffset() || y < top || y >= top + mCanvas->GetHeight())
      return -1;

   //The controls of a layer keep their own clicks.
   for (int i = 0; i < static_cast<int>(seqLayers.size()); ++i)
   {
      if (mLayerNameTextbox[i]->GetRect(true).contains(x, y) ||
          mLayerEnableCheckbox[i]->GetRect(true).contains(x, y) ||
          mLayerSettingsButton[i]->GetRect(true).contains(x, y))
         return -1;
   }

   return GetLayerAt(y);
}

void SongCanvas::DrawLayerDragging()
{
   ofPushStyle();

   const float top = mCanvas->GetPosition(true).y;
   const float layerHeight = mCanvas->GetHeight() / seqLayers.size();
   const float rowWidth = GetCanvasStartXOffset() + mCanvas->GetWidth() - 2;
   const ofColor highlight(255, 200, 0);

   //Preview which layer pressing here would pick up.
   if (mDraggedLayer == -1 && mHoveredLayer != -1 && mHoveredLayer < static_cast<int>(seqLayers.size()) && gHoveredModule == this)
   {
      const float hoverY = top + mHoveredLayer * layerHeight;
      ofFill();
      ofSetColor(highlight, 30);
      ofRect(2, hoverY, rowWidth, layerHeight, 0);
      ofNoFill();
      ofSetLineWidth(1);
      ofSetColor(highlight, 150);
      ofRect(2, hoverY, rowWidth, layerHeight, 0);
   }

   ofFill();
   if (mDraggedLayer != -1)
   {
      //Dim the layer being moved.
      ofSetColor(0, 0, 0, 110);
      ofRect(2, top + mDraggedLayer * layerHeight, rowWidth, layerHeight, 0);

      //Highlight the position it will take, from the moment the grip is pressed.
      const float targetY = top + mLayerDropIndex * layerHeight;
      ofSetColor(highlight, 40);
      ofRect(2, targetY, rowWidth, layerHeight, 0);
      ofNoFill();
      ofSetLineWidth(1);
      ofSetColor(highlight, 180);
      ofRect(2, targetY, rowWidth, layerHeight, 0);
      ofFill();

      //A solid line on the edge where it gets inserted.
      if (mLayerDropIndex != mDraggedLayer)
      {
         const float edgeY = mLayerDropIndex > mDraggedLayer ? targetY + layerHeight : targetY;
         ofSetColor(highlight);
         ofRect(2, edgeY - 1.5f, rowWidth, 3, 0);
      }

      //A label following the cursor: which layer is held, and which position it would get.
      const std::string label = seqLayers[mDraggedLayer].layerName + "  >  " + ofToString(mLayerDropIndex + 1);
      const float labelWidth = GetStringWidth(label, 11) + 12;
      const float labelY = ofClamp(mLayerDragY - 9, top, top + mCanvas->GetHeight() - 18);
      const float labelX = 28 + LayerMarginWidth;
      ofSetColor(20, 20, 20, 235);
      ofRect(labelX, labelY, labelWidth, 18, 3);
      ofNoFill();
      ofSetColor(highlight);
      ofRect(labelX, labelY, labelWidth, 18, 3);
      DrawTextNormal(label, labelX + 6, labelY + 13, 11);
   }

   ofPopStyle();
}

void SongCanvas::SetupCanvasElement(SongCanvasNote* element) const
{
   if (GetSelectedRackPart())
      element->SetupBase(GetSelectedRackPart());
   else
   {
      assert(mIsLoading);
   }
}
void SongCanvas::CanvasElementAdditionSuppressed(float posX, float posY)
{
   mFlashRackStartTime = ofGetGlobalTimeSeconds();
}
//Incoming event from a note bring removed from the base Canvas
void SongCanvas::ElementRemoved(CanvasElement* element)
{
   //Exiting a clip can change other modules' controls, which must not deadlock against the audio thread.
   ScopedMutex audioMutex(TheSynth->GetAudioMutex(), "SongCanvas rack");
   std::lock_guard lock(mAudioStateMutex);
   SongCanvasNote* sElement = dynamic_cast<SongCanvasNote*>(element);
   if (mClipPitchTarget == sElement)
      mClipPitchTarget = nullptr;
   if (mClipBarTarget == sElement)
      mClipBarTarget = nullptr;
   if (mFadeDragClip == sElement)
      mFadeDragClip = nullptr;
   if (mCutClip == sElement)
      mCutClip = nullptr;
   mAudioNotes.erase(std::remove(mAudioNotes.begin(), mAudioNotes.end(), sElement), mAudioNotes.end());
   //If any of them are playing, we send notes off.
   for (int i = 0; i < mActiveElements.size(); ++i)
   {
      if (mActiveElements[i] == sElement)
      {
         sElement->GetRackElement()->OnExit(sElement, gTime);
         mActiveElements.erase(mActiveElements.begin() + i);
         --i;
      }
   }
   mPartCanvasDirty = true;
   //Then we flag the Canvas as dirty, so we don't stress the DAW too much with pointless regenerations.
}
void SongCanvas::CanvasElementClicked(CanvasElement* element)
{
   auto* note = dynamic_cast<SongCanvasNote*>(element);
   if (mLastClickedNote == note)
   {
      if (ofGetGlobalTimeSeconds() - mLastClickedNoteTime < 0.4f)
      {
         mRackGrid->SetSelectedGridElement(note->GetRackElement());
      }
   }
   mLastClickedNoteTime = ofGetGlobalTimeSeconds();
   mLastClickedNote = note;
}

bool SongCanvas::CanvasElementRightClicked(CanvasElement* element, float x, float y)
{
   auto* clip = dynamic_cast<SongCanvasNoteSampler*>(element);
   if (clip == nullptr)
   {
      auto* note = dynamic_cast<SongCanvasNote*>(element);
      //The choice applies to the whole selection when one of its clips is clicked.
      std::vector<Looper*> loopers;
      int numBars = 0;
      int current = -1;
      bool mixed = false;
      for (auto* selected : GetClipBarClips(note))
      {
         GetClipLoopers(selected, loopers);
         if (loopers.empty())
            continue;
         for (auto* looper : loopers)
            numBars = std::max({ numBars, looper->GetNumBars(), 1 });
         mixed = mixed || (current != -1 && current != selected->mLoopStartBar);
         current = selected->mLoopStartBar;
      }
      if (note == nullptr)
         return false;

      mClipBarDropdown->Clear();
      AddMuteOption(mClipBarDropdown, note);
      if (numBars > 0)
         mClipBarDropdown->AddLabel("loop: free", 0);
      for (int bar = 1; bar <= numBars; ++bar)
         mClipBarDropdown->AddLabel("loop starts at bar " + ofToString(bar), bar);
      mClipBarTarget = note;
      mClipBarSelection = mixed ? -1 : current; //With -1 any choice counts as a change.
      auto pos = mCanvas->GetPosition(true);
      mClipBarDropdown->SetPosition(pos.x + x, pos.y + y);
      mClipBarDropdown->OnClicked(1, 1, false);
      mClipBarDropdown->SetPosition(-2000, -2000);
      return true;
   }

   mClipPitchDropdown->Clear();
   AddMuteOption(mClipPitchDropdown, clip);
   for (int semitones = 12; semitones >= -12; --semitones)
      mClipPitchDropdown->AddLabel("pitch " + std::string(semitones > 0 ? "+" : "") + ofToString(semitones), 48 + semitones);
   mClipPitchTarget = clip;
   mClipPitchSelection = clip->mPitch;
   auto p = mCanvas->GetPosition(true);
   mClipPitchDropdown->SetPosition(p.x + x, p.y + y);
   mClipPitchDropdown->OnClicked(1, 1, false);
   mClipPitchDropdown->SetPosition(-2000, -2000);
   return true;
}

//Offers to unmute when all the clips it applies to are muted.
void SongCanvas::AddMuteOption(DropdownList* list, SongCanvasNote* clicked) const
{
   bool allMuted = true;
   for (auto* clip : GetClipBarClips(clicked))
      allMuted = allMuted && clip->mMuted;
   list->AddLabel(allMuted ? "unmute" : "mute", kMuteOption);
}

void SongCanvas::ToggleClipMute(SongCanvasNote* clicked)
{
   std::lock_guard lock(mAudioStateMutex);
   const auto clips = GetClipBarClips(clicked);
   bool allMuted = true;
   for (auto* clip : clips)
      allMuted = allMuted && clip->mMuted;
   for (auto* clip : clips)
      clip->mMuted = !allMuted;
}

std::vector<SongCanvasNote*> SongCanvas::GetClipBarClips(SongCanvasNote* clicked) const
{
   if (clicked == nullptr)
      return {};
   if (!clicked->GetHighlighted())
      return { clicked };
   std::vector<SongCanvasNote*> clips;
   for (auto* element : mCanvas->GetElements())
   {
      if (element->GetHighlighted())
         clips.push_back(static_cast<SongCanvasNote*>(element));
   }
   return clips;
}

//Gets all the canvas elements which have said rack as a parent.
std::vector<SongCanvasNote*> SongCanvas::GetAllCanvasElementsOfRack(const SongCanvasRackElement* element) const
{
   auto elms = mCanvas->GetElements();
   std::vector<SongCanvasNote*> output;
   for (int i = 0; i < elms.size(); ++i)
   {
      auto celm = dynamic_cast<SongCanvasNote*>(elms[i]);
      if (celm->GetRackElement() == element)
         output.push_back(celm);
   }
   return output;
}
std::vector<SongCanvasNote*> SongCanvas::GetAllCanvasElementsOfLayer(const int layerIndex) const
{
   auto elms = mCanvas->GetElements();
   std::vector<SongCanvasNote*> output;
   for (int i = 0; i < elms.size(); ++i)
   {
      if (elms[i]->mRow == layerIndex)
      {
         output.push_back(dynamic_cast<SongCanvasNote*>(elms[i]));
      }
   }
   return output;
}
SongCanvasRackElement* SongCanvas::GetRackPartWithID(int id) const
{
   auto RE = GetAllRackElements();
   for (int i = 0; i < RE.size(); ++i)
   {
      if (RE[i]->mInternalRackID == id)
      {
         return RE[i];
      }
   }
   return nullptr;
}


SongCanvasRackElement* SongCanvas::GetSelectedRackPart() const
{
   auto e = mRackGrid->GetSelectedGridElement();
   if (e == nullptr)
      return nullptr;
   return dynamic_cast<SongCanvasRackElement*>(e);
}
void SongCanvas::OnElementLoaded(FlowGridElement* element)
{
   AddNewRackPart(dynamic_cast<SongCanvasRackElement*>(element), false);
}
void SongCanvas::UserUpdatedCanvasTimeline(float newLoopMin, float newLoopMax)
{
   if (newLoopMin == 0 && newLoopMax == mCanvas->GetLength())
   {
      mCanvasTimeline->SetBaseColour(ofColor(25, 25, 25));
   }
   else
   {
      mCanvasTimeline->SetBaseColour(ofColor(180, 0, 0));
   }
}

void SongCanvas::OnReset()
{
   std::lock_guard lock(mAudioStateMutex);
   for (auto el : mActiveElements)
   {
      el->GetRackElement()->OnExit(el, gTime);
   }
   mActiveElements.clear();
   for (auto* enabler : mEnablers)
      enabler->ReleaseFade(gTime);
   ReleaseLoopOffsets(gTime);
}

void SongCanvas::OnTransportAdvanced(float amount)
{
   if (mResetNextBuffer)
   {
      TheTransport->SetQueuedMeasure(gTime, mMeasureStart + mCanvas->mLoopStart);
      mResetNextBuffer = false;
   }

   std::lock_guard lock(mAudioStateMutex);

   //A save made during playback keeps targets switched on. Once everything is loaded, switch them
   //all off, so that only the clips under the playhead switch them on again below.
   if (mSwitchOffEnablersAfterLoad && !TheSynth->IsLoadingState())
   {
      mSwitchOffEnablersAfterLoad = false;
      if (IsEnabled())
      {
         for (auto* enabler : mEnablers)
         {
            //An enabler without clips is left as the user set it.
            if (!GetAllCanvasElementsOfRack(enabler).empty())
               enabler->OnExit(nullptr, gTime);
         }
         ResetLoopOffsetsAfterLoad(gTime);
      }
   }

   double lookaheadBufferMs = gBufferSizeMs * 2;
   double lookAheadTime;
   double extendedLookaheadTime = TheTransport->GetMeasureTime(gTime + gBufferSizeMs * 5);
   const double previousTime = mTime;
   const bool followsTransport = mLocalMode && mLocalSynced && mOnEndMeasure == enumOEMLoop;
   if (!mLocalMode || (mLocalMode && mLocalSynced && mOnEndMeasure == enumOEMLoop))
   {
      mTime = TheTransport->GetMeasureTime(gTime);
      //After a transport reset it briefly waits near the end of a measure: show where it's about to land.
      if (TheTransport->IsWaitingForDownbeat(gTime))
         mTime = TheTransport->GetQueuedMeasure();
      lookAheadTime = TheTransport->GetMeasureTime(gTime + lookaheadBufferMs);
   }
   else
   {
      if (!mLocalStopped)
      {
         mTime += amount;
      }
      lookAheadTime = mTime + amount * 2; //Local loop mode wraps this below.
   }

   if (mLastTime > mTime || mTime == 0)
   {
      mLoopQueued = false;
   }

   mLastTime = mTime;


   if (!mLocalMode) //Global Time ops
   {

      bool timelineLoopActive = true;
      if (mCanvas->mLoopEnd == mCanvas->GetLength() && mCanvas->mLoopStart == 0)
         timelineLoopActive = false;

      bool tryQueueLoop = false;
      bool tryStop = false;
      //The loop region only applies while the playhead is before its end. Placed after it, playback carries on.
      const double loopEndTime = mMeasureStart + mCanvas->mLoopEnd;
      if (timelineLoopActive && mTime < loopEndTime)
      {
         if (extendedLookaheadTime > loopEndTime)
         {
            tryQueueLoop = true;
         }
      }
      else if (mOnEndMeasure == EnumOnEndMeasure::enumOEMLoop)
      {
         if (extendedLookaheadTime > mMeasureStart + mCanvas->GetLength())
         {
            tryQueueLoop = true;
         }
      }
      else if (mOnEndMeasure == EnumOnEndMeasure::enumOEMStop)
      {
         if (extendedLookaheadTime > mMeasureStart + mCanvas->GetLength())
         {
            tryStop = true;
            tryQueueLoop = true;
         }
      }
      if (tryQueueLoop && !mLoopQueued)
      {
         TheTransport->SetQueuedMeasure(gTime, mMeasureStart + mCanvas->mLoopStart);
         mLoopQueued = true;
         if (tryStop && !TheSynth->IsAudioPaused())
            TheSynth->SetAudioPaused(true);
      }
      //The loop region is relative to the start of the canvas.
      const double playheadMeasure = mTime - mMeasureStart;
      double lookAheadMeasure = lookAheadTime - mMeasureStart;
      const double loopLength = mCanvas->mLoopEnd - mCanvas->mLoopStart;
      const bool looping = timelineLoopActive || mOnEndMeasure == EnumOnEndMeasure::enumOEMLoop;
      //Only look ahead around the loop when the playhead is about to reach its end.
      //Anywhere else, including outside the loop, clips follow where the playhead really is.
      if (looping && loopLength > 0 && playheadMeasure < mCanvas->mLoopEnd && lookAheadMeasure >= mCanvas->mLoopEnd)
         lookAheadMeasure = mCanvas->mLoopStart + fmod(lookAheadMeasure - mCanvas->mLoopStart, loopLength);
      lookAheadTime = lookAheadMeasure + mMeasureStart;
      mCanvasRelativeTime = lookAheadMeasure / mMeasureCount;
   }
   else //Local time Ops
   {
      const double loopStart = mCanvas->mLoopStart;
      const double loopEnd = mCanvas->mLoopEnd;
      const double loopLength = loopEnd - loopStart;
      const double canvasEnd = mCanvas->GetLength();

      if (mOnEndMeasure == enumOEMLoop && loopLength > 0)
      {
         if (followsTransport)
         {
            mTime = loopStart + std::fmod(mTime - loopStart, loopLength);
         }
         else if (previousTime < loopEnd && mTime >= loopEnd) //Playback reached the end of the loop.
         {
            mTime = loopStart + std::fmod(mTime - loopStart, loopLength);
         }
         else if (mTime >= canvasEnd) //Played to the end after being placed past the loop.
         {
            mTime = loopStart;
         }
         //Elsewhere, including after the loop, the playhead stays where it was put.

         lookAheadTime = mTime + amount * 2;
         if (mTime < loopEnd && lookAheadTime >= loopEnd)
            lookAheadTime = loopStart + std::fmod(lookAheadTime - loopStart, loopLength);
      }
      else
      {
         if (mOnEndMeasure == enumOEMStop && !mLocalStopped &&
             ((previousTime <= loopEnd && mTime > loopEnd) || mTime > canvasEnd))
         {
            mTime = loopStart;
            mLocalStopped = true;
         }
         lookAheadTime = mTime + amount * 2;
      }
      mCanvasRelativeTime = lookAheadTime / mMeasureCount;
   }
   if (IsEnabled())
   {
      if (mCanvasRelativeTime <= 1)
      {
         //Every clip is checked where it is now, so that moving or resizing one takes effect at once.
         const auto& cL = mAudioNotes;

         for (int i = 0; i < cL.size(); ++i)
         {
            if (cL[i]->GetStart() <= mCanvasRelativeTime && cL[i]->GetEnd() > mCanvasRelativeTime)
            {
               if (seqLayers[cL[i]->mRow].enabled && !cL[i]->mMuted && cL[i]->GetRackElement()->IsRackEnabled())
               {
                  if (!IsCanvasElementActive(cL[i]))
                  {
                     double evTime = GetEventTime(lookAheadTime, mCanvasRelativeTime, cL[i]->GetStart());
                     mActiveElements.push_back(cL[i]);
                     cL[i]->GetRackElement()->OnEnter(cL[i], evTime);
                  }
                  cL[i]->GetRackElement()->OnProcessTransport();
               }
               else if (IsCanvasElementActive(cL[i]))
               {
                  //Its clip, layer or part was just switched off. Only exit once, so that what it
                  //drives can still be changed by hand or by others afterwards.
                  auto* rack = cL[i]->GetRackElement();
                  //The same part may still be playing from a clip on another layer.
                  if (!rack->IsRackEnabled() || !rack->NoteOverlapSustain() || !CheckNoteOverlap(cL[i], mCanvasRelativeTime))
                     rack->OnExit(cL[i], gTime);
                  RemoveFromVector(cL[i], mActiveElements);
               }
            }
         }
      }

      //Now cull the unused ones.
      for (int i = 0; i < mActiveElements.size(); ++i)
      {
         if (mActiveElements[i]->GetStart() > mCanvasRelativeTime || mActiveElements[i]->GetEnd() < mCanvasRelativeTime)
         {
            bool overlapSustain = mActiveElements[i]->GetRackElement()->NoteOverlapSustain();
            bool canExit = true;
            if (overlapSustain)
               canExit = !CheckNoteOverlap(mActiveElements[i], mCanvasRelativeTime); //If overlapping, we still dispose, but we skip the exit call.
            if (canExit)
            {
               double evTime = GetEventTime(lookAheadTime, mCanvasRelativeTime, mActiveElements[i]->GetEnd());
               mActiveElements[i]->GetRackElement()->OnExit(mActiveElements[i], evTime);
            }
            mActiveElements.erase(mActiveElements.begin() + i);
            i--;
         }
      }
   }
   else
   {
      //If we're disabled, clean up.
      for (int i = 0; i < mActiveElements.size(); ++i)
      {
         double evTime = GetEventTime(lookAheadTime, mCanvasRelativeTime, mActiveElements[i]->GetEnd());
         mActiveElements[i]->GetRackElement()->OnExit(mActiveElements[i], evTime);
         mActiveElements.erase(mActiveElements.begin() + i);
         i--;
      }
   }

   //After clips have exited, so that things are switched off before their level is put back.
   UpdateFades(gTime);
   UpdateLoopOffsets(gTime);
}

void SongCanvas::GetClipLoopers(SongCanvasNote* clip, std::vector<Looper*>& loopers) const
{
   loopers.clear();
   if (clip == nullptr)
      return;
   auto* enabler = dynamic_cast<SongCanvasRackEnabler*>(clip->GetRackElement());
   if (enabler != nullptr && !enabler->mEnablerInverted)
      enabler->GetLoopers(loopers);
}

float SongCanvas::GetLooperOffset(Looper* looper) const
{
   auto* control = looper->FindUIControl("offset", false);
   return control != nullptr ? control->GetValue() : 0;
}

void SongCanvas::SetLooperOffset(Looper* looper, float offset, double time)
{
   if (auto* control = looper->FindUIControl("offset", false))
      control->SetValue(offset, time);
}

//Shifts loopers so that their chosen bar starts exactly where the clip does, wherever it is placed.
void SongCanvas::UpdateLoopOffsets(double time)
{
   for (auto& shifted : mShiftedLoopers)
      shifted.wanted = false;

   //A looper follows the transport. This is how many measures that is ahead of the canvas.
   const double canvasStart = mLocalMode ? TheTransport->GetMeasureTime(time) - mTime : mMeasureStart;
   const double canvasLength = GetCanvasLengthInMeasures();

   //Later clips come last, so they win when two share a looper.
   for (auto* clip : mActiveElements)
   {
      if (clip->mLoopStartBar <= 0)
         continue;
      GetClipLoopers(clip, mLooperScratch);
      const double clipStart = canvasStart + clip->GetStart() * canvasLength;
      for (auto* looper : mLooperScratch)
      {
         const int numBars = looper->GetNumBars();
         if (numBars <= 0)
            continue;
         double shift = std::fmod(clip->mLoopStartBar - 1 - clipStart, numBars);
         if (shift < 0)
            shift += numBars;
         const float offset = static_cast<float>(shift / numBars * looper->GetLoopLength());

         const auto isThisLooper = [looper](const ShiftedLooper& s)
         {
            return s.looper == looper;
         };
         auto found = std::find_if(mShiftedLoopers.begin(), mShiftedLoopers.end(), isThisLooper);
         if (found == mShiftedLoopers.end())
         {
            const float current = GetLooperOffset(looper);
            mShiftedLoopers.push_back({ looper, current, current, offset, true });
         }
         else
         {
            found->wantedOffset = offset;
            found->wanted = true;
         }
      }
   }

   for (size_t i = 0; i < mShiftedLoopers.size();)
   {
      auto& shifted = mShiftedLoopers[i];
      const bool gone = shifted.looper->IsDeleted();
      if (!gone && shifted.wanted)
      {
         //Only set on a change, so that the offset can still be moved by hand in between.
         //With local time the position jitters slightly, so small differences are ignored there.
         const float length = static_cast<float>(shifted.looper->GetLoopLength());
         const float difference = std::abs(shifted.setOffset - shifted.wantedOffset);
         const float tolerance = mLocalMode ? length * .001f : 1;
         if (std::min(difference, length - difference) > tolerance)
         {
            SetLooperOffset(shifted.looper, shifted.wantedOffset, time);
            shifted.setOffset = GetLooperOffset(shifted.looper);
            shifted.wantedOffset = shifted.setOffset;
         }
         ++i;
         continue;
      }
      if (!gone && GetLooperOffset(shifted.looper) == shifted.setOffset)
         SetLooperOffset(shifted.looper, shifted.restoreOffset, time);
      mShiftedLoopers.erase(mShiftedLoopers.begin() + i);
   }
}

void SongCanvas::ReleaseLoopOffsets(double time)
{
   for (auto& shifted : mShiftedLoopers)
   {
      if (!shifted.looper->IsDeleted() && GetLooperOffset(shifted.looper) == shifted.setOffset)
         SetLooperOffset(shifted.looper, shifted.restoreOffset, time);
   }
   mShiftedLoopers.clear();
}

//A save made during playback keeps loopers shifted, so put those that clips shift back to no offset.
void SongCanvas::ResetLoopOffsetsAfterLoad(double time)
{
   std::vector<Looper*> loopers;
   for (auto* clip : mAudioNotes)
   {
      if (clip->mLoopStartBar <= 0)
         continue;
      GetClipLoopers(clip, loopers);
      for (auto* looper : loopers)
         SetLooperOffset(looper, 0, time);
   }
}

//A small label on enabler clips of loopers: the chosen starting bar, or else the bar each loop length would be on.
void SongCanvas::DrawClipLoopBar(SongCanvasNote* clip, const ofRectangle& rect) const
{
   std::vector<Looper*> loopers;
   GetClipLoopers(clip, loopers);
   if (loopers.empty())
      return;

   std::string label;
   bool offBeat = false;
   if (clip->mLoopStartBar > 0)
      label = "bar " + ofToString(clip->mLoopStartBar);
   else if (!mLocalMode) //With local time, where the clip falls in the loops isn't known in advance.
   {
      const double clipStart = mMeasureStart + clip->GetStart() * GetCanvasLengthInMeasures();
      std::vector<int> lengths;
      for (auto* looper : loopers)
      {
         const int numBars = looper->GetNumBars();
         if (numBars <= 1 || std::find(lengths.begin(), lengths.end(), numBars) != lengths.end())
            continue;
         lengths.push_back(numBars);
         double position = std::fmod(clipStart, numBars); //In bars from the start of the loop.
         if (position < 0)
            position += numBars;
         if (position > numBars - .005)
            position = 0;
         offBeat = offBeat || position > .005;
         const bool wholeBar = std::abs(position - std::round(position)) < .005;
         const std::string bar = wholeBar ? ofToString(static_cast<int>(std::round(position)) + 1) : ofToString(position + 1, 2);
         label += (label.empty() ? "" : " ") + bar + "/" + ofToString(numBars);
      }
   }
   if (label.empty())
      return;

   const float width = GetStringWidth(label, 8) + 4;
   if (width > rect.width - 2 || rect.height < 12)
      return;
   ofPushStyle();
   ofFill();
   ofSetColor(0, 0, 0, 140);
   ofRect(ofRectangle(rect.x + rect.width - width - 1, rect.y + rect.height - 10, width, 9), 1);
   if (offBeat)
      ofSetColor(255, 130, 90);
   else
      ofSetColor(230, 230, 230);
   DrawTextNormal(label, rect.x + rect.width - width + 1, rect.y + rect.height - 3, 8);
   ofPopStyle();
}

//Fades the values that enablers are connected to, while a clip with fades is playing.
void SongCanvas::UpdateFades(double time)
{
   const double canvasLength = GetCanvasLengthInMeasures();
   const double measure = mCanvasRelativeTime * canvasLength;
   for (auto* enabler : mEnablers)
   {
      //Where clips of an enabler overlap, the loudest wins.
      float level = -1;
      for (const auto* note : mActiveElements)
      {
         if (note->GetRackElement() != enabler)
            continue;
         const double start = note->GetStart() * canvasLength;
         level = MAX(level, note->GetBasicFadeLevel(measure - start, note->GetEnd() * canvasLength - start));
      }
      enabler->UpdateFade(level < 0 ? 1 : level, time);
   }
}

void SongCanvas::GetCrossfades(const SongCanvasNoteSampler* clip, SongCanvasCrossfades& cross) const
{
   std::lock_guard lock(mAudioStateMutex);
   cross = SongCanvasCrossfades();
   cross.mInPoint = clip->mCrossPoint;
   cross.mInShape = clip->mCrossShape;
   if (clip->mMuted)
      return;
   const double start = clip->GetStart();
   const double end = clip->GetEnd();
   const double kTolerance = .00001; //Clips that only touch don't overlap.
   for (auto* note : mAudioNotes)
   {
      auto* other = dynamic_cast<SongCanvasNoteSampler*>(note);
      if (other == nullptr || other == clip || other->mMuted || other->mRow != clip->mRow)
         continue;
      auto* rack = dynamic_cast<SongCanvasRackSampler*>(note->GetRackElement());
      if (rack == nullptr || !rack->CanBeHeard())
         continue;

      //Only partial overlaps: a clip entirely inside another plays along with it.
      const double otherStart = note->GetStart();
      const double otherEnd = note->GetEnd();
      if (otherStart < start - kTolerance && otherEnd > start + kTolerance && otherEnd < end - kTolerance)
      {
         const double length = (otherEnd - start) * GetCanvasLengthInMeasures();
         if (length > cross.mIn)
         {
            cross.mIn = length;
            cross.mInClip = other;
         }
      }
      if (otherStart > start + kTolerance && otherStart < end - kTolerance && otherEnd > end + kTolerance)
      {
         const double length = (end - otherStart) * GetCanvasLengthInMeasures();
         if (length > cross.mOut)
         {
            cross.mOut = length;
            cross.mOutClip = other;
            cross.mOutPoint = other->mCrossPoint;
            cross.mOutShape = other->mCrossShape;
         }
      }
   }
}

bool SongCanvas::ShowsFadeHandles(const SongCanvasNote* note) const
{
   if (mFadeDragClip != nullptr)
      return mFadeDragClip == note;
   return mCanvas->GetElementHovered() == note;
}

void SongCanvas::DrawClipFades(SongCanvasNote* clip, ofRectangle rect)
{
   const float visible = clip->mVisibleEnd - clip->mVisibleStart;
   const double measures = (clip->GetEnd() - clip->GetStart()) * GetCanvasLengthInMeasures();
   const double length = measures * GetFadeUnitsPerMeasure(clip);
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
   SongCanvasCrossfades cross; //Only samplers crossfade.
   if (auto* sampler = dynamic_cast<SongCanvasNoteSampler*>(clip))
      GetCrossfades(sampler, cross);
   const float crossInWidth = cross.mIn / measures * width;
   const float crossOutWidth = cross.mOut / measures * width;
   const ofColor lineColor = clip->mDarkText ? ofColor(25, 25, 25) : ofColor(255, 255, 255);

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
            ofVertex(ofLerp(cornerX, fadeX, progress), ofLerp(bottom, top, SongCanvasNote::ShapeFade(progress, point, shape)));
         }
      };
      //The whole zone of the fade is darkened, as a plain rectangle: filling the area above the curve
      //instead made a shape that flickered where it ran along the curve.
      ofFill();
      ofSetColor(0, 0, 0, 90);
      ofRect(std::min(cornerX, fadeX), top, std::abs(fadeX - cornerX), bottom - top, 0);
      ofNoFill();
      ofSetColor(lineColor, 220);
      ofSetLineWidth(1);
      ofBeginShape();
      addCurve();
      ofEndShape();
   };
   //The other clip's side of a crossfade is drawn too, as one clip covers the other.
   auto drawCrossfade = [&](float from, float to, double point, double shape)
   {
      ofNoFill();
      ofSetColor(lineColor, 220);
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
   const bool hovered = ShowsFadeHandles(clip);
   auto drawCrossHandle = [&](float from, float to, double point, double shape)
   {
      if (to - from < SongCanvasNote::kMinWidthForShape)
         return;
      const float x = ofLerp(from, to, point);
      const float y = ofLerp(bottom, top, shape);
      const float radius = SongCanvasNote::kFadeHandleSize / 2;
      ofFill();
      ofSetColor(255, 255, 255);
      ofCircle(x, y, radius);
      ofNoFill();
      ofSetColor(0, 0, 0);
      ofCircle(x, y, radius);
   };
   //Either clip of the pair shows it, as one of them may cover the other's drawing.
   if (cross.mIn > 0 && (hovered || ShowsFadeHandles(cross.mInClip)))
      drawCrossHandle(left, left + crossInWidth, cross.mInPoint, cross.mInShape);
   if (cross.mOut > 0 && (hovered || ShowsFadeHandles(cross.mOutClip)))
      drawCrossHandle(right - crossOutWidth, right, cross.mOutPoint, cross.mOutShape);

   if (width >= SongCanvasNote::kMinWidthForFades && hovered)
   {
      const float size = SongCanvasNote::kFadeHandleSize;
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
         if (std::abs(fadeX - cornerX) < SongCanvasNote::kMinWidthForShape)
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

bool SongCanvas::CanClipFade(const SongCanvasNote* clip) const
{
   if (dynamic_cast<const SongCanvasNoteSampler*>(clip) != nullptr)
      return true;
   auto* enabler = dynamic_cast<SongCanvasRackEnabler*>(clip->GetRackElement());
   return enabler != nullptr && enabler->CanFade();
}

double SongCanvas::GetFadeUnitsPerMeasure(const SongCanvasNote* clip) const
{
   return dynamic_cast<const SongCanvasNoteSampler*>(clip) != nullptr ? TheTransport->MsPerBar() / 1000 : 1;
}

SongCanvasNote* SongCanvas::GetFadeHandleAt(float x, float y, bool& isFadeIn, FadeHandle& handle) const
{
   const auto canvasPos = mCanvas->GetPosition(true);
   const float canvasX = x - canvasPos.x;
   const float canvasY = y - canvasPos.y;
   if (canvasX < 0 || canvasX > mCanvas->GetWidth() || canvasY < 0 || canvasY > mCanvas->GetHeight())
      return nullptr;

   const auto& elements = mCanvas->GetElements();
   for (int i = static_cast<int>(elements.size()) - 1; i >= 0; --i) //Topmost first.
   {
      const ofRectangle rect = elements[i]->GetRect(false, false);
      if (!rect.contains(canvasX, canvasY))
         continue;

      auto* clip = dynamic_cast<SongCanvasNote*>(elements[i]);
      if (clip == nullptr || !CanClipFade(clip) || rect.width < SongCanvasNote::kMinWidthForFades)
         return nullptr;

      const double length = (clip->GetEnd() - clip->GetStart()) * GetCanvasLengthInMeasures() * GetFadeUnitsPerMeasure(clip);
      if (length <= 0)
         return nullptr;
      double fadeIn, fadeOut;
      clip->GetFades(length, fadeIn, fadeOut);
      SongCanvasCrossfades cross; //Only samplers crossfade.
      if (auto* sampler = dynamic_cast<SongCanvasNoteSampler*>(clip))
         GetCrossfades(sampler, cross);
      const float halfSize = SongCanvasNote::kFadeHandleSize / 2;
      const float left = rect.x + halfSize;
      const float right = rect.x + rect.width - halfSize;
      const float inX = std::clamp<float>(rect.x + fadeIn / length * rect.width, left, right);
      const float outX = std::clamp<float>(rect.x + rect.width * (1 - fadeOut / length), left, right);
      //A crossfaded end has no handles.
      const float inDistance = cross.mIn > 0 ? FLT_MAX : std::abs(canvasX - inX);
      const float outDistance = cross.mOut > 0 ? FLT_MAX : std::abs(canvasX - outX);
      if (canvasY <= rect.y + SongCanvasNote::kFadeHandleSize + 3 && MIN(inDistance, outDistance) <= halfSize + 2)
      {
         //Handles can meet in the middle, then the side that was pressed decides.
         isFadeIn = inDistance == outDistance ? canvasX < inX : inDistance < outDistance;
         handle = FadeHandle::Length;
         return clip;
      }

      //The round handle of a fade, placed as it is drawn.
      const float top = rect.y + rect.height * .025f;
      const float bottom = rect.y + rect.height * .975f;
      auto isOnShapeHandle = [&](double fade, float cornerX, double point, double shape)
      {
         const float width = fade / length * rect.width;
         if (width < SongCanvasNote::kMinWidthForShape)
            return false;
         const float handleX = cornerX + (cornerX == rect.x ? width : -width) * point;
         return std::abs(canvasX - handleX) <= halfSize + 2 && std::abs(canvasY - ofLerp(bottom, top, shape)) <= halfSize + 2;
      };
      //The handle of a crossfade belongs to the later of its two clips.
      const double measures = (clip->GetEnd() - clip->GetStart()) * GetCanvasLengthInMeasures();
      auto isOnCrossHandle = [&](double overlap, float from, double point, double shape)
      {
         const float width = overlap / measures * rect.width;
         if (width < SongCanvasNote::kMinWidthForShape)
            return false;
         return std::abs(canvasX - (from + width * point)) <= halfSize + 2 && std::abs(canvasY - ofLerp(bottom, top, shape)) <= halfSize + 2;
      };
      handle = FadeHandle::Crossfade;
      isFadeIn = true;
      if (cross.mIn > 0 && isOnCrossHandle(cross.mIn, rect.x, cross.mInPoint, cross.mInShape))
         return clip;
      const float outStart = rect.x + rect.width - static_cast<float>(cross.mOut / measures) * rect.width;
      if (cross.mOut > 0 && isOnCrossHandle(cross.mOut, outStart, cross.mOutPoint, cross.mOutShape))
         return cross.mOutClip;

      handle = FadeHandle::Shape;
      isFadeIn = cross.mIn <= 0 && isOnShapeHandle(fadeIn, rect.x, clip->mFadeInPoint, clip->mFadeInShape);
      if (isFadeIn || (cross.mOut <= 0 && isOnShapeHandle(fadeOut, rect.x + rect.width, clip->mFadeOutPoint, clip->mFadeOutShape)))
         return clip;
      return nullptr;
   }
   return nullptr;
}

void SongCanvas::DragFadeHandle(float x, float y)
{
   std::lock_guard lock(mAudioStateMutex);
   const double unitsPerMeasure = GetFadeUnitsPerMeasure(mFadeDragClip);
   const double visibleMeasures = mCanvas->mViewEnd - mCanvas->mViewStart;
   const double measure = mCanvas->mViewStart + (x - mCanvas->GetPosition(true).x) / mCanvas->GetWidth() * visibleMeasures;
   const double start = mFadeDragClip->GetStart() * GetCanvasLengthInMeasures();
   const double end = mFadeDragClip->GetEnd() * GetCanvasLengthInMeasures();
   const double length = (end - start) * unitsPerMeasure;
   double fadeIn, fadeOut;
   mFadeDragClip->GetFades(length, fadeIn, fadeOut);

   if (mDraggingFadeHandle != FadeHandle::Length) //A round handle follows the cursor within its fade.
   {
      const bool crossfade = mDraggingFadeHandle == FadeHandle::Crossfade;
      auto* sampler = dynamic_cast<SongCanvasNoteSampler*>(mFadeDragClip);
      double fade = mDraggingFadeIn ? fadeIn : fadeOut;
      if (crossfade)
      {
         if (sampler == nullptr)
            return;
         SongCanvasCrossfades cross;
         GetCrossfades(sampler, cross);
         fade = cross.mIn * unitsPerMeasure;
      }
      if (fade <= 0)
         return;
      const ofRectangle rect = mFadeDragClip->GetRect(false, false);
      const float bottom = mCanvas->GetPosition(true).y + rect.y + rect.height * .975f;
      const double fromSilence = (mDraggingFadeIn ? measure - start : end - measure) * unitsPerMeasure;
      double point = std::clamp(fromSilence / fade, SongCanvasNote::kMinFadePoint, SongCanvasNote::kMaxFadePoint);
      double shape = std::clamp<double>((bottom - y) / (rect.height * .95f), 0.0, 1.0);
      //Easy to reach the very bottom, where everything before the point is silent, and the very top.
      const bool atEnd = shape < .04 || shape > .96;
      if (shape < .04)
         shape = 0;
      else if (shape > .96)
         shape = 1;
      if (crossfade)
      {
         const double defaultShape = SongCanvasNoteSampler::kDefaultCrossShape;
         if (!atEnd && std::abs(point - .5) < .05 && std::abs(shape - defaultShape) < .08) //Easy to get back to the default.
         {
            point = .5;
            shape = defaultShape;
         }
         sampler->mCrossPoint = point;
         sampler->mCrossShape = shape;
         return;
      }
      //Easy to get back to a straight line, and to its middle.
      if (!atEnd && std::abs(point - .5) < .05 && std::abs(shape - .5) < .08)
         point = shape = .5;
      else if (!atEnd && std::abs(shape - point) < .06)
         shape = point;
      (mDraggingFadeIn ? mFadeDragClip->mFadeInPoint : mFadeDragClip->mFadeOutPoint) = point;
      (mDraggingFadeIn ? mFadeDragClip->mFadeInShape : mFadeDragClip->mFadeOutShape) = shape;
      return;
   }

   const double longest = length - (mDraggingFadeIn ? fadeOut : fadeIn);
   const double dragged = (mDraggingFadeIn ? measure - start : end - measure) * unitsPerMeasure;
   double fade = std::clamp(dragged, 0.0, std::max(longest, 0.0));
   if (fade / unitsPerMeasure / visibleMeasures * mCanvas->GetWidth() < 3) //Easy to remove by dragging back to the corner.
      fade = 0;
   mFadeDragClip->mFadeIn = mDraggingFadeIn ? fade : fadeIn;
   mFadeDragClip->mFadeOut = mDraggingFadeIn ? fadeOut : fade;
   if (fade == 0) //A new fade starts out straight.
   {
      (mDraggingFadeIn ? mFadeDragClip->mFadeInPoint : mFadeDragClip->mFadeOutPoint) = .5;
      (mDraggingFadeIn ? mFadeDragClip->mFadeInShape : mFadeDragClip->mFadeOutShape) = .5;
   }
}

bool SongCanvas::IsOnResizeEdge(float x, float y) const
{
   const auto canvasPos = mCanvas->GetPosition(true);
   const float canvasX = x - canvasPos.x;
   const float canvasY = y - canvasPos.y;
   const float reach = 3 / gDrawScale; //The same as the canvas uses.
   for (auto* element : mCanvas->GetElements())
   {
      if (!element->IsResizable())
         continue;
      const ofRectangle rect = element->GetRect(false, false);
      if (canvasY >= rect.y && canvasY < rect.y + rect.height &&
          (std::abs(rect.x - canvasX) < reach || std::abs(rect.x + rect.width - canvasX) < reach))
         return true;
   }
   return false;
}

SongCanvasNote* SongCanvas::GetClipAt(float x, float y) const
{
   const auto canvasPos = mCanvas->GetPosition(true);
   const float canvasX = x - canvasPos.x;
   const float canvasY = y - canvasPos.y;
   if (canvasX < 0 || canvasX > mCanvas->GetWidth() || canvasY < 0 || canvasY > mCanvas->GetHeight())
      return nullptr;

   const auto& elements = mCanvas->GetElements();
   for (int i = static_cast<int>(elements.size()) - 1; i >= 0; --i) //Topmost first.
   {
      if (elements[i]->GetRect(false, false).contains(canvasX, canvasY))
         return dynamic_cast<SongCanvasNote*>(elements[i]);
   }
   return nullptr;
}

double SongCanvas::GetCanvasPositionAt(float x) const
{
   const double visibleMeasures = mCanvas->mViewEnd - mCanvas->mViewStart;
   //Limited to what is in view, so that dragging past the edge doesn't select what can't be seen.
   const double inView = std::clamp<double>((x - mCanvas->GetPosition(true).x) / mCanvas->GetWidth(), 0, 1);
   const double measure = mCanvas->mViewStart + inView * visibleMeasures;
   return measure / GetCanvasLengthInMeasures();
}

bool SongCanvas::GetCutRange(double& from, double& to) const
{
   if (mCutClip == nullptr || std::abs(mCutDragX - mCutPressX) <= 3) //A click alone cuts nothing.
      return false;

   const double a = GetCanvasPositionAt(mCutPressX);
   const double b = GetCanvasPositionAt(mCutDragX);
   //Every grid step touched by the drag is selected.
   const double columns = mCanvas->GetNumCols();
   const double kTolerance = .001;
   from = std::floor(std::min(a, b) * columns + kTolerance) / columns;
   to = std::ceil(std::max(a, b) * columns - kTolerance) / columns;
   from = std::max<double>(from, mCutClip->GetStart());
   to = std::min<double>(to, mCutClip->GetEnd());
   return to > from;
}

void SongCanvas::CutSelectedRange()
{
   ScopedMutex audioMutex(TheSynth->GetAudioMutex(), "SongCanvas rack");
   std::lock_guard lock(mAudioStateMutex);
   double from, to;
   if (!GetCutRange(from, to))
      return;

   SongCanvasNote* clip = mCutClip;
   const double start = clip->GetStart();
   const double end = clip->GetEnd();
   const double shortest = 1.0 / 64 / GetCanvasLengthInMeasures();
   const bool keepLeft = from - start >= shortest;
   const bool keepRight = end - to >= shortest;
   if (!keepLeft && !keepRight)
   {
      mCanvas->RemoveElement(clip);
      CanvasUpdated(mCanvas);
      return;
   }

   SongCanvasNote* right = nullptr;
   if (keepRight)
   {
      right = clip;
      if (keepLeft)
      {
         right = dynamic_cast<SongCanvasNote*>(clip->CreateDuplicate());
         mCanvas->AddElement(right);
      }
   }

   //Each part keeps its own end of the fades. The new edges start without one.
   const double unitsPerCanvas = GetCanvasLengthInMeasures() * GetFadeUnitsPerMeasure(clip);
   double fadeIn, fadeOut;
   clip->GetFades((end - start) * unitsPerCanvas, fadeIn, fadeOut);
   if (right != nullptr)
   {
      right->mFadeIn = 0;
      right->mFadeInPoint = .5;
      right->mFadeInShape = .5;
      right->mFadeOut = fadeOut;
   }
   if (keepLeft)
   {
      clip->mFadeIn = fadeIn;
      clip->mFadeOut = 0;
      clip->mFadeOutPoint = .5;
      clip->mFadeOutShape = .5;
   }

   //A sampler clip also has to know which audio each part plays.
   if (auto* sample = dynamic_cast<SongCanvasNoteSampler*>(clip))
   {
      const double secondsPerCanvas = GetCanvasLengthInMeasures() * TheTransport->MsPerBar() / 1000;
      if (auto* rightSample = dynamic_cast<SongCanvasNoteSampler*>(right))
      {
         if (rightSample->mDuration >= 0)
         {
            rightSample->mTrimStart = sample->mTrimStart + (to - start) * secondsPerCanvas * rightSample->GetPlaybackRate();
            rightSample->mDuration = (end - to) * secondsPerCanvas;
         }
         rightSample->mCrossPoint = .5;
         rightSample->mCrossShape = SongCanvasNoteSampler::kDefaultCrossShape;
      }
      if (keepLeft && sample->mDuration >= 0)
         sample->mDuration = (from - start) * secondsPerCanvas;
   }

   if (right != nullptr)
   {
      right->SetEnd(static_cast<float>(end));
      right->SetStart(static_cast<float>(to), false);
   }
   if (keepLeft)
      clip->SetEnd(static_cast<float>(from));
   CanvasUpdated(mCanvas);
}

void SongCanvas::DrawCutSelection()
{
   double from, to;
   if (!GetCutRange(from, to))
      return;

   const auto canvasPos = mCanvas->GetPosition(true);
   const double visibleMeasures = mCanvas->mViewEnd - mCanvas->mViewStart;
   auto toX = [&](double position)
   {
      const double x = (position * GetCanvasLengthInMeasures() - mCanvas->mViewStart) / visibleMeasures;
      return canvasPos.x + static_cast<float>(std::clamp(x, 0.0, 1.0)) * mCanvas->GetWidth();
   };
   const ofRectangle rect = mCutClip->GetRect(false, false);

   ofPushStyle();
   ofFill();
   ofSetColor(255, 40, 40, 150);
   ofRect(toX(from), canvasPos.y + rect.y, toX(to) - toX(from), rect.height, 0);
   ofPopStyle();
}

double SongCanvas::GetEventTime(double lookAheadTime, double lookAheadPos, double eventPos) const
{
   double cursorAdvanceSinceEvent = lookAheadPos - eventPos;
   if (cursorAdvanceSinceEvent < 0)
      cursorAdvanceSinceEvent += 1;
   double time = lookAheadTime - cursorAdvanceSinceEvent * TheTransport->MsPerBar() * mMeasureCount;
   if (time < gTime)
      time = gTime;
   return time;
}

bool SongCanvas::CheckNoteOverlap(SongCanvasNote* note, double relativeCanvasTime) const
{
   //True if another playing clip of the same rack is under the playhead, such as an adjacent or overlapping one.
   auto rack = note->GetRackElement();

   for (auto* n : mAudioNotes)
   {
      if (n == note || n->GetRackElement() != rack || n->mMuted || !IsLayerActive(n->mRow))
         continue;

      if (relativeCanvasTime >= n->GetStart() && relativeCanvasTime <= n->GetEnd())
         return true;
   }

   return false;
}

void SongCanvas::onFlowGridResize(float newBoundsX, float newBoundsY, float oldBoundsX, float oldBoundsY)
{
   if (mRackAddNewButton == nullptr)
      return; //Not yet ready.

   float diff = newBoundsY - oldBoundsY;
   mRackAddNewButton->GetDimensions(newBoundsX, newBoundsY);
   mRackAddNewButton->SetDimensions(newBoundsX, mFlowGridRows * FlowGridRowHeightSize);
   FeatureResize(0, diff);
}
void SongCanvas::onFlowGridNewSelection(FlowGridElement* element)
{
   //Guaranteed to be valid.
   mCanvas->SetAllowElementPlacement(true);
   if (element != GetSelectedRackPart() && GetSelectedRackPart() != nullptr)
   {
      SetRackElementRenameState(GetSelectedRackPart(), false);
   }
}
void SongCanvas::onFlowGridSelectionCleared(FlowGridElement* element)
{
   mCanvas->SetAllowElementPlacement(false);
}

void SongCanvas::DisposeElement(IClickable* element)
{
   RemoveUIControl(dynamic_cast<IUIControl*>(element));
   delete element;
}
//Called on a 64n interval, which is very fast.
void SongCanvas::OnTimeEvent(double time)
{
}

//Attempt to resize based on the addition/removal of a feature.
void SongCanvas::LoadLayout(const ofxJSONElement& moduleInfo)
{
   mModuleSaveData.LoadBool("show_real_time", moduleInfo, false);
   mModuleSaveData.LoadBool("auto_scale_measure_count", moduleInfo, true);
   mModuleSaveData.LoadBool("start_end_measure_mode", moduleInfo, false);
   EnumMap samplerPreviewAudio;
   samplerPreviewAudio["two_seconds_or_less"] = 0;
   samplerPreviewAudio["never"] = 1;
   samplerPreviewAudio["always"] = 2;
   mModuleSaveData.LoadEnum<EnumSamplerAudioPreviewMode>("sampler_preview_audio_on_click", moduleInfo, 0, nullptr, &samplerPreviewAudio);

   mModuleSaveData.LoadBool("reset_button_also_stops", moduleInfo, false);
   EnumMap mapCols;
   mapCols["red"] = 0;
   mapCols["pink"] = 1;
   mapCols["yellow"] = 2;
   mapCols["cyan"] = 3;
   mapCols["green"] = 4;
   mapCols["orange"] = 5;
   mapCols["purple"] = 6;
   mapCols["blue"] = 7;
   mapCols["white"] = 8;
   mapCols["black"] = 9;
   mapCols["glass"] = 10;
   mapCols["carbon"] = 11;
   mapCols["checkerboard"] = 12;
   mapCols["transport"] = 13;
   mapCols["rgb"] = 14;
   mapCols["pride"] = 15;
   mapCols["trans"] = 16;
   mModuleSaveData.LoadEnum<EnumSongCanvasStyle>("global_colour_style", moduleInfo, 0, nullptr, &mapCols);
   mModuleSaveData.LoadEnum<EnumSongCanvasStyle>("local_colour_style", moduleInfo, 1, nullptr, &mapCols);
}
void SongCanvas::SetUpFromSaveData()
{
   mAutoScaleMeasureCount = mModuleSaveData.GetBool("auto_scale_measure_count");
   mStartEndMeasureMode = mModuleSaveData.GetBool("start_end_measure_mode");
   mResetButtonAlsoStops = mModuleSaveData.GetBool("reset_button_also_stops");
   mShowRealTime = mModuleSaveData.GetBool("show_real_time");

   mGlobalModeColor = mModuleSaveData.GetEnum<EnumSongCanvasStyle>("global_colour_style");
   mLocalModeColor = mModuleSaveData.GetEnum<EnumSongCanvasStyle>("local_colour_style");

   mSamplerAudioPreviewMode = mModuleSaveData.GetEnum<EnumSamplerAudioPreviewMode>("sampler_preview_audio_on_click");

   for (auto rack : mRackGrid->GetAllElements())
   {
      dynamic_cast<SongCanvasRackElement*>(rack)->SongCanvasOptionsUpdated();
   }
   Resize(mWidth, mHeight);
}
void SongCanvas::SaveLayout(ofxJSONElement& moduleInfo)
{
}
void SongCanvas::SaveState(FileStreamOut& out)
{
   out << GetModuleSaveStateRev(); //Updating to newer versions? Check this handy variable!

   out << (int)seqLayers.size();

   //save our canvas state
   for (int i = 0; i < seqLayers.size(); ++i)
   {
      out << seqLayers[i].enabled;
      out << seqLayers[i].layerName;
      out << seqLayers[i].soloed;
      out << seqLayers[i].enabledBeforeSolo;
   }

   //Removed mixers can linger until the audio thread disposes of them. They no longer have cables to save.
   std::vector<SongCanvasMixer*> mixers;
   for (auto* mixer : mMixers)
   {
      if (!mixer->mIsDeleted)
         mixers.push_back(mixer);
   }
   out << static_cast<int>(mixers.size());
   for (auto* mixer : mixers)
   {
      out << mixer->mMixerIndex;
      mixer->Save(out);
   }


   //now the racks.
   out << mFlowGridRows;
   out << mInternalRackIDCounter; //We have to save this increment, so we don't get bugs where racks get assigned duplicate ids.
   mRackGrid->SaveElements(out);
   mRackGrid->SaveRowLayout(out);

   //Let's save the canvas states now.
   mCanvas->SaveState(out);

   //More misc stuff
   out << mPartNameCount;
   out << IsEnabled();

   out << mLocalMode;
   out << mMeasureStart;
   out << mMeasureCount;
   out << mAutoScaleMeasureCount;
   out << mCanvas->mLoopStart;
   out << mCanvas->mLoopEnd;

   out << mPreviousGlobalEndMeasure;
   out << mPreviousLocalEndMeasure;
   out << mLocalStopped;
   out << mLocalSynced;
   out << mOnEndMeasure;
   out << mTime;


   out << mCanvasIntervalInt;
   out << mCanvasElementIndex;

   out << mBottomOffsetTarget;

   out << mWidth;
   out << mHeight;
   out << mUserPreferredWidth;
   out << mUserPreferredHeight;
}
void SongCanvas::LoadState(FileStreamIn& in, int rev)
{
   ScopedMutex audioMutex(TheSynth->GetAudioMutex(), "SongCanvas rack");
   mIsLoading = true;
   mLoadingRev = rev;
   //A copy of this module shares its targets with the original, which may be playing them.
   mSwitchOffEnablersAfterLoad = !TheSynth->IsDuplicatingModule();
   mLastMsPerBar = -1; //Forces clip lengths to be refreshed once the tempo is known.
   int canvasLayerCount;

   //restore our canvas
   in >> canvasLayerCount;

   //Delete the starter layers first.
   for (int i = 0; i < 5; ++i)
   {
      DeleteLayer(0);
   }
   for (int i = 0; i < canvasLayerCount; ++i)
   {
      bool lD1;
      std::string lD2;
      in >> lD1;
      in >> lD2;

      SongCanvasLayer layer{ 0, lD1, lD2 };
      if (rev >= 19)
      {
         in >> layer.soloed;
         in >> layer.enabledBeforeSolo;
      }

      AddNewLayer(i, layer);
   }

   //If we have any mixers to load, do so now. So they'll be there if the racks need them
   if (rev >= 6)
   {
      int mixerCount;
      in >> mixerCount;
      for (int i = 0; i < mixerCount; ++i)
      {
         int mixerIdx;
         in >> mixerIdx;
         auto mixer = new SongCanvasMixer(this, mixerIdx);
         mixer->CreateUIControls();
         mixer->Load(in);
         mMixers.push_back(mixer);
      }
   }

   auto re = GetAllRackElements();
   //clean up our starter rack.
   for (int i = 0; i < re.size(); ++i)
   {
      DeleteRackElement(re[i]);
   }

   //now load our real rack.
   if (rev >= 9)
      in >> mFlowGridRows;
   in >> mInternalRackIDCounter;
   mRackGrid->LoadElements(new SongCanvasRackFactory(this), in);
   if (rev >= 12)
      mRackGrid->LoadRowLayout(in);

   //time to set up our Canvas and scaling now
   //OLD CANVAS LOADING
   if (rev <= 8)
   {
      int i1;
      float f1;
      float f2;
      in >> i1;
      mCanvas->SetNumRows(i1);
      in >> i1;
      //mCanvas->SetNumCols(i1);no longer used
      in >> f1;
      mCanvas->SetLength(f1);
      in >> f1;
      in >> f2;
      mWidth = f1;
      mHeight = f2;
      in >> mFlowGridRows;
      //Load the canvas elements...
      std::vector<SongCanvasNote*> celms;
      in >> i1;
      for (int i = 0; i < i1; ++i)
      {
         SongCanvasNote* celm = new SongCanvasNote(mCanvas);
         celm->LoadState(in);
         celm = ConvertLegacyElement(celm);
         mCanvas->AddElement(celm);
      }

      float vStart, vEnd;
      in >> vStart;
      in >> vEnd;
      mCanvas->mViewStart = vStart;
      mCanvas->mViewEnd = vEnd;
   }
   else //NEW CANVAS LOADING
   {
      mCanvas->LoadState(in);
   }

   //Clips whose rack element is missing can't be used.
   const auto loadedElements = mCanvas->GetElements(); //A copy, as we remove from the original.
   for (auto* element : loadedElements)
   {
      if (dynamic_cast<SongCanvasNote*>(element)->GetRackElement() == nullptr)
         mCanvas->RemoveElement(element);
   }

   //Repair clips that earlier builds allowed to leave the layers or to get a negative length.
   const float minClipColumns = mCanvas->GetNumCols() / mCanvas->GetLength() / 64;
   for (auto* element : mCanvas->GetElements())
   {
      element->mRow = CLAMP(element->mRow, 0, static_cast<int>(seqLayers.size()) - 1);
      if (element->mLength <= 0)
         element->mLength = minClipColumns;
   }

   CanvasUpdated(mCanvas);
   //More misc stuff.
   in >> mPartNameCount;
   bool enableState;
   in >> enableState;


   in >> mLocalMode;
   in >> mMeasureStart;
   in >> mMeasureCount;
   in >> mAutoScaleMeasureCount;

   in >> mCanvas->mLoopStart;
   in >> mCanvas->mLoopEnd;


   in >> mPreviousGlobalEndMeasure;
   in >> mPreviousLocalEndMeasure;
   in >> mLocalStopped;
   in >> mLocalSynced;
   in >> mOnEndMeasure;
   float t;
   in >> t;
   if (mLocalMode)
   {
      mSyncButton->SetEnabled(!mLocalSynced);
      mTime = t;
   }


   in >> mCanvasIntervalInt;
   mCanvasInterval = (NoteInterval)mCanvasIntervalInt;

   if (rev >= 6)
   {
      in >> mCanvasElementIndex;
   }

   if (rev >= 7)
   {
      //Prevents a potentially distracting animation from playing on load.
      in >> mBottomOffsetTarget;
      mBottomOffsetSize = mBottomOffsetTarget;
   }

   if (rev >= 10)
   {
      in >> mWidth;
      in >> mHeight;

      in >> mUserPreferredWidth;
      in >> mUserPreferredHeight;
   }

   UserUpdatedCanvasTimeline(mCanvas->mLoopStart, mCanvas->mLoopEnd);
   SortMixers();


   mReloadMeasureLoadFlag = true;
   SetEnabled(enableState);

   for (auto elm : mRackGrid->GetAllElements())
   {
      auto rack = dynamic_cast<SongCanvasRackElement*>(elm);
      rack->OnLoadFinish();
   }

   SetUpFromSaveData();

   mIsLoading = false;
}

SongCanvasNote* SongCanvas::ConvertLegacyElement(SongCanvasNote* element) const
{
   auto parent = element->GetRackElement();
   if (dynamic_cast<SongCanvasRackSampler*>(parent) != nullptr) //Legacy Sampler, let's actually return the correct type.
   {
      auto nElem = new SongCanvasNoteSampler(mCanvas);
      nElem->mCol = element->mCol;
      nElem->mLength = element->mLength;
      nElem->mRow = element->mRow;
      nElem->mOffset = element->mOffset;
      nElem->mFactoryArgs = parent->GetRackNoteFactoryArgs();
      nElem->SetupBase(GetRackPartWithID(element->GetRackParentId()));
      delete element; //Dispose our old element. We will no longer be using it.
      return nElem;
   }
   return element;
}

/////////////////////
///RACK MANAGEMENT///
/////////////////////


void SongCanvas::SetRackElementRenameState(SongCanvasRackElement* element, bool renaming)
{
   if (element == nullptr)
      return;
   if (renaming)
   {
      if (GetSelectedRackPart() != element)
      {
         mRackRenameTextBox->ClearInput();
         mRackRenameTextBox->ClearActiveKeyboardFocus(false);
         if (GetSelectedRackPart() != nullptr)
         {
            GetSelectedRackPart()->SetRenameState(false);
         }
      }
      mCurrentElementBeingRenamed = element;
      mRackRenameTextBox->SetShowing(true);
      mRackRenameTextBox->SetText(*element->GetName());
      mRackRenameTextBox->UpdateDisplayString();
      mRackRenameTextBox->SelectAll();
      mRackRenameTextBox->MakeActiveTextEntry(false);
      element->SetRenameState(true);
   }
   else
   {
      mRackRenameTextBox->SetShowing(false);
      mRackRenameTextBox->ClearInput();
      mRackRenameTextBox->ClearActiveKeyboardFocus(false);

      if (mCurrentElementBeingRenamed != nullptr)
      {
         mCurrentElementBeingRenamed->SetRenameState(false);
         mCurrentElementBeingRenamed = nullptr;
      }
   }
}


void SongCanvas::SetNewRackDropdownContext(SongCanvasRackElement* element)
{
   mRightClickDropdownElementContext = element;
}

void SongCanvas::AddNewRackPart(SongCanvasRackElement* element, bool autoSetup)
{
   ScopedMutex audioMutex(TheSynth->GetAudioMutex(), "SongCanvas rack");
   std::lock_guard lock(mAudioStateMutex);
   if (autoSetup)
   {
      mRackGrid->AddFlowElement(element);
      if (auto* enabler = dynamic_cast<SongCanvasRackEnabler*>(element))
         enabler->AssignUnusedColor();
   }

   if (auto audioR = dynamic_cast<SongCanvasAudioRackElement*>(element))
   {
      if (autoSetup)
      {
         if (audioR->GetMixerIndex() == -1)
         {
            //No mixer defined yet, setting as 0

            //Ensure we have a mixer available.
            audioR->SetMixer(GetMixer(0));
         }
      }
      mAudioRacks.push_back(audioR);
   }
   if (auto* enabler = dynamic_cast<SongCanvasRackEnabler*>(element))
      mEnablers.push_back(enabler);
}

void SongCanvas::DeleteRackElement(SongCanvasRackElement* element)
{
   ScopedMutex audioMutex(TheSynth->GetAudioMutex(), "SongCanvas rack");
   std::lock_guard<std::recursive_mutex> renderLock(TheSynth->GetRenderLock());
   std::lock_guard lock(mAudioStateMutex);
   if (element == mCurrentElementBeingRenamed)
      mCurrentElementBeingRenamed = nullptr;
   auto res = GetAllCanvasElementsOfRack(element);
   for (auto re : res)
   {
      mCanvas->RemoveElement(re);
   }
   if (auto* enabler = dynamic_cast<SongCanvasRackEnabler*>(element))
   {
      enabler->ReleaseFade(gTime);
      RemoveFromVector(enabler, mEnablers);
   }
   //If an audio element, we'll have to do some extra disposal.
   if (auto* audioElement = dynamic_cast<SongCanvasAudioRackElement*>(element))
   {
      if (auto* sampler = dynamic_cast<SongCanvasRackSampler*>(audioElement))
         sampler->ReleaseSample();
      RemoveFromVector(audioElement, mAudioRacks);
      mScheduleMixerSort = true; //Its mixer may be unused now.
   }

   //Disconnect it from everything, the object itself stays around.
   TheTransport->RemoveListener(element);
   IUIControl::DestroyCablesTargetingControls(element->GetUIControls());
   element->SetEnabled(false);
   element->Exit();
   mRackGrid->RemoveFlowElement(element);
}
std::vector<SongCanvasRackElement*> SongCanvas::GetAllRackElements() const
{
   std::vector<SongCanvasRackElement*> output;
   auto elms = mRackGrid->GetAllElements();
   for (int i = 0; i < elms.size(); ++i)
   {
      auto relm = dynamic_cast<SongCanvasRackElement*>(elms[i]);
      output.push_back(relm);
   }
   return output;
}

void SongCanvas::OpenRightClickRackMenu(SongCanvasRackElement* element)
{
   auto p = element->GetPosition(true);
   SetNewRackDropdownContext(element);

   mRackElementRightClickDropdown->Clear();

   auto rackPartOptions = element->GetRightClickOptions();

   for (int i = 0; i < rackPartOptions.size(); ++i)
   {
      mRackElementRightClickDropdown->AddLabel(rackPartOptions[i].mLabel, rackPartOptions[i].mValue);
   }
   if (element->IsRackEnabled())
      mRackElementRightClickDropdown->AddLabel("disable", (int)RackElementRightClickBaseOptions::Disable);
   else
      mRackElementRightClickDropdown->AddLabel("enable", (int)RackElementRightClickBaseOptions::Enable);

   mRackElementRightClickDropdown->AddLabel("rename", (int)RackElementRightClickBaseOptions::Rename);
   mRackElementRightClickDropdown->AddLabel("---", 0);
   mRackElementRightClickDropdown->AddLabel("delete", (int)RackElementRightClickBaseOptions::Delete);

   //The list highlights its current value. Without this, that would be whatever was picked last.
   mRackElementRightClickIndex = element->GetHighlightedRightClickOption();

   mRackElementRightClickDropdown->SetPosition(p.x, p.y);
   mRackElementRightClickDropdown->OnClicked(1, 1, false);
   mRackElementRightClickDropdown->SetPosition(-500, -500);
}

void SongCanvas::ProcessRackElementRightClickDropdown(DropdownList* list)
{
   if (mRightClickDropdownElementContext == nullptr)
      return;

   switch (static_cast<RackElementRightClickBaseOptions>(mRackElementRightClickIndex))
   {
      case RackElementRightClickBaseOptions::Nothing: break;
      case RackElementRightClickBaseOptions::Rename:
      {
         SetRackElementRenameState(mRightClickDropdownElementContext, true);
      }
      break;
      case RackElementRightClickBaseOptions::Delete:
      {
         mRackRenameTextBox->SetPosition(-500, -500);
         mRackRenameTextBox->ClearInput();
         mRackRenameTextBox->ClearActiveKeyboardFocus(false);
         DeleteRackElement(mRightClickDropdownElementContext);
         mRightClickDropdownElementContext = nullptr;
         mCanvas->SetAllowElementPlacement(false);
      }
      break;
      case RackElementRightClickBaseOptions::Enable:
         mRightClickDropdownElementContext->SetRackEnabled(true);
         break;
      case RackElementRightClickBaseOptions::Disable:
         mRightClickDropdownElementContext->SetRackEnabled(false);
         break;
      default:
      {
         //Handle additional options here.
         mRightClickDropdownElementContext->HandleRightClickDropdown(mRackElementRightClickIndex);
      }
      break;
   }
}

bool SongCanvas::IsRackActive(SongCanvasRackElement* rackPart) const
{
   std::lock_guard lock(mAudioStateMutex);
   for (auto p : mActiveElements)
   {
      if (p->GetRackElement() == rackPart)
         return true;
   }
   return false;
}

//////////////////////
///Audio Processing///
//////////////////////

bool SongCanvas::GetPlayheadMeasures(int sampleOffset, double& measures) const
{
   const double offsetMs = sampleOffset * gInvSampleRateMs;
   if (!mLocalMode)
   {
      if (TheTransport->IsWaitingForDownbeat(gTime + offsetMs))
         return false;
      //The transport accounts for queued loop jumps.
      measures = TheTransport->GetMeasureTime(gTime + offsetMs) - mMeasureStart;
      return true;
   }

   if (mLocalStopped)
      return false;

   measures = mTime + offsetMs / TheTransport->MsPerBar();
   const double loopLength = mCanvas->mLoopEnd - mCanvas->mLoopStart;
   if (mOnEndMeasure == enumOEMLoop && loopLength > 0 && mTime < mCanvas->mLoopEnd && measures >= mCanvas->mLoopEnd)
      measures -= loopLength;
   return true;
}

void SongCanvas::Process(double time)
{
   PROFILER(SongCanvas);

   std::lock_guard lock(mAudioStateMutex);

   //Check if there's mixers in need of dumping.
   while (!mMixerDisposalQueue.empty())
   {
      const auto d = mMixerDisposalQueue[mMixerDisposalQueue.size() - 1];
      RemoveFromVector(d, mMixers);
      delete d;
      mMixerDisposalQueue.pop_back();
   }

   if (!mEnabled)
      return;

   //Process the audio making racks
   for (int i = 0; i < mAudioRacks.size(); ++i)
   {
      mAudioRacks[i]->Process(time);
   }
   //Process the outputting mixers
   for (int i = 0; i < mMixers.size(); ++i)
   {
      mMixers[i]->Process();
   }
}

//Gets the mixer in that index. If no mixer of that index exists, one is created automatically.
SongCanvasMixer* SongCanvas::GetMixer(int index)
{
   std::lock_guard lock(mAudioStateMutex);
   assert(index >= 0); //No negative mixers please.
   assert(index <= 99); //Keep it sane please.

   SongCanvasMixer* rMixer = nullptr;
   for (auto mixer : mMixers)
   {
      if (!mixer->mIsDeleted && mixer->mMixerIndex == index)
      {
         rMixer = mixer;
      }
   }
   if (!rMixer)
   {
      rMixer = new SongCanvasMixer(this, index);
      rMixer->CreateUIControls();
      mMixers.push_back(rMixer);
   }

   SortMixers(index);
   if (mMixerOrphanAudioTarget)
   {
      rMixer->AddOrphanTarget(mMixerOrphanAudioTarget, mMixerOrphanSourceCoord);
      mMixerOrphanAudioTarget = nullptr;
   }
   FeatureResize(0, 0);
   return rMixer;
}
//Returns the mixer with that index. Will not automatically create one.
SongCanvasMixer* SongCanvas::GetMixerRef(int index) const
{
   std::lock_guard lock(mAudioStateMutex);
   for (auto mixer : mMixers)
   {
      if (!mixer->mIsDeleted && mixer->mMixerIndex == index)
         return mixer;
   }
   return nullptr;
}

void SongCanvas::SortMixers(int reserveIndex)
{
   std::lock_guard lock(mAudioStateMutex);
   std::sort(mMixers.begin(), mMixers.end(), [](SongCanvasMixer* a, SongCanvasMixer* b)
             {
                return a->mMixerIndex < b->mMixerIndex;
             });
   std::vector mixUsers(mMixers.size(), 0);

   if (reserveIndex != -1)
   {
      int idx = 0;
      for (auto mixer : mMixers)
      {
         if (!mixer->mIsDeleted && mixer->mMixerIndex == reserveIndex)
         {
            mixUsers[idx]++;
            break;
         }
         idx++;
      }
   }

   //Get all the users in audio racks
   for (auto mixerUsers : mAudioRacks)
   {
      if (!mixerUsers->GetMixer())
         continue;
      auto idx = mixerUsers->GetMixer()->mMixerIndex;
      for (int i = 0; i < mMixers.size(); ++i)
      {
         auto mixer = mMixers[i];
         if (!mixer->mIsDeleted && mixer->mMixerIndex == idx)
         {
            mixUsers[i]++;
            break;
         }
      }
   }
   //Now delete the mixers who don't have any.
   for (int i = 0; i < mixUsers.size(); ++i)
   {
      if (mixUsers[i] == 0 && !mMixers[i]->mIsDeleted)
      {
         auto gg = mMixers[i];
         ScheduleMixerDisposal(gg);
      }
   }

   //Now set the footer size depending on the number of mixers.
   UpdateSongCanvasMixerYSpacing();
}
//Runs on the UI thread. Clips are only ever looked up and resized from here, as the UI adds and removes them.
void SongCanvas::Poll()
{
   //The parts take their container from the SongCanvas when they are created. It changes when the SongCanvas is
   //put in a prefab, and their cable outputs are placed by their container.
   for (auto* rack : GetAllRackElements())
   {
      if (rack != nullptr && rack->GetOwningContainer() != GetOwningContainer())
         rack->SetOwningContainer(GetOwningContainer());
   }

   //Every module is loaded by now. Put back values that were saved in the middle of a fade.
   for (auto* enabler : mEnablers)
   {
      if (enabler->HasPendingFadeRestore())
      {
         ScopedMutex audioMutex(TheSynth->GetAudioMutex(), "SongCanvas rack");
         std::lock_guard lock(mAudioStateMutex);
         enabler->ApplyPendingFadeRestore(gTime);
      }
   }

   std::lock_guard lock(mAudioStateMutex);

   //Audio interrupted by a pause would be faded out on resume, heard as a bump if the playhead moved.
   if (TheSynth->IsAudioPaused())
   {
      for (auto* rack : mAudioRacks)
      {
         if (auto* sampler = dynamic_cast<SongCanvasRackSampler*>(rack))
            sampler->ClearStreams();
      }
   }

   //Are we having fun with the Tempo (or time signature)? Update it here:
   if (mLastMsPerBar != TheTransport->MsPerBar())
   {
      mLastMsPerBar = TheTransport->MsPerBar();
      for (int i = 0; i < mAudioRacks.size(); ++i)
      {
         mAudioRacks[i]->OnTempoUpdated();
      }
   }

   if (mPartCanvasDirty)
   {
      mPartCanvasDirty = false;
      CanvasUpdated(mCanvas);
   }
}

void SongCanvas::PostRepatch(PatchCableSource* cableSource, bool fromUserClick)
{
   std::lock_guard lock(mAudioStateMutex);
   //Mixers are currently responsible for knowing if the cable belongs to them.
   for (auto m : mMixers)
   {
      m->PostRepatch(cableSource, fromUserClick);
   }
}

void SongCanvas::SetMixerControlsState(bool active, int mixerIndex)
{
   std::lock_guard lock(mAudioStateMutex);
   if (!active)
   {
      mMixerControlsSelected = nullptr;
   }
   else
   {
      for (auto mixer : mMixers)
      {
         if (mixer->mMixerIndex == mixerIndex)
         {
            mMixerControlsSelected = mixer;
         }
      }
   }
   UpdateSongCanvasMixerYSpacing();
}

void SongCanvas::SampleDropped(int x, int y, Sample* sample)
{
   std::string newPartName = "Part " + std::to_string(mPartNameCount);
   SongCanvasRackSampler* newSampler = new SongCanvasRackSampler(newPartName, this);
   AddNewRackPart(newSampler);
   newSampler->SampleDropped(x, y, sample);
   IncrementInternalRackId();
   mPartNameCount++;
}

void SongCanvas::FilesDropped(std::vector<std::string> files, int x, int y)
{
   if (files.empty())
      return;
   Sample* sample = SongCanvasRackSampler::ReadSampleFile(files[0]);
   if (sample == nullptr) //Not audio: don't leave an empty sampler behind.
      return;

   std::string newPartName = "Part " + std::to_string(mPartNameCount);
   SongCanvasRackSampler* newSampler = new SongCanvasRackSampler(newPartName, this);
   AddNewRackPart(newSampler);
   newSampler->SetSample(sample);
   IncrementInternalRackId();
   mPartNameCount++;
}

void SongCanvas::UpdateSongCanvasMixerYSpacing()
{
   std::lock_guard lock(mAudioStateMutex);
   float target = 16;
   if (!mMixers.empty())
   {
      for (int i = 0; i < mMixers.size(); ++i)
      {
         if (!mMixers[i]->mIsDeleted)
            target = 32;
      }
   }


   if (MixerControlsEnabled())
   {
      target += mMixerControlsYOffset + kMixerControlsHeight;
      mMixerControlsDrawHeightTarget = kMixerControlsHeight;
   }
   else
   {
      mMixerControlsDrawHeightTarget = 0;
   }

   mBottomOffsetTarget = target;
   if (mBottomOffsetSize != mBottomOffsetTarget)
      mFlagResizeAnimationNeeded = true;
}
void SongCanvas::ScheduleMixerDisposal(SongCanvasMixer* mixer)
{
   std::lock_guard lock(mAudioStateMutex);
   if (mixer == nullptr || mixer->mIsDeleted)
      return;
   if (mMixerControlsSelected == mixer)
      mMixerControlsSelected = nullptr;
   mixer->PreDispose();
   mMixerDisposalQueue.push_back(mixer);
}
