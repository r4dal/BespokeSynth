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
//  SongCanvasSections.cpp
//  Bespoke
//
//  The sections of SongCanvas: named markers on the measure bar, a slider that jumps between them,
//  and looping the one that is playing.
//

#include "SongCanvas.h"
#include "SongCanvasNote.h"
#include "SynthGlobals.h"
#include "ModularSynth.h"

namespace
{
   constexpr float kSectionTextSize = 10;
   constexpr float kSectionHandleWidth = 6; //Drags the marker. The rest of its tag lets clicks through.
   constexpr size_t kMaxSectionNameLength = 8; //Even the widest name of this length fits the slider.

   //A text entry that stops at the longest section name.
   class SectionNameEntry : public TextEntry
   {
   public:
      using TextEntry::TextEntry;
      void OnKeyPressed(int key, bool isRepeat) override
      {
         //Names are lowercase, which takes less room.
         if (key >= 'A' && key <= 'Z' && !(GetKeyModifiers() & kModifier_Command))
            key += 'a' - 'A';
         TextEntry::OnKeyPressed(key, isRepeat);

         //Takes back what was just typed or pasted beyond the limit.
         size_t length = strlen(GetText());
         while (length > kMaxSectionNameLength && IKeyboardFocusListener::GetActiveKeyboardFocus() == this)
         {
            TextEntry::OnKeyPressed(juce::KeyPress::backspaceKey, false);
            if (strlen(GetText()) == length)
               break;
            length = strlen(GetText());
         }
      }
   };
}

std::string SongCanvasSectionSlider::GetDisplayValue(float val) const
{
   return mSongCanvas->GetSectionLabel(static_cast<int>(std::round(val)));
}

void SongCanvas::CreateSectionControls()
{
   mSectionSlider = new SongCanvasSectionSlider(this, &mSectionNumber);
   mSectionSlider->SetShowName(false);
   mLoopSectionCheckbox = new Checkbox(this, "loop section", 0, 0, &mLoopSection);
   mLoopSectionCheckbox->SetOverrideDisplayName("loop"); //Leaves room for the slider next to it.
   mSectionDropdown = new DropdownList(this, "section menu", -100, -100, &mSectionMenuChoice);
   mSectionDropdown->SetCableTargetable(false);
   mSectionNameEntry = new SectionNameEntry(this, "section name", -500, -500, 10, &mSectionName);
   mSectionNameEntry->SetRequireEnter(true);
   mSectionNameEntry->SetCableTargetable(false);
   mSectionNameEntry->SetShowing(false);
}

//They sit left of the measure bar, above the layers.
void SongCanvas::DrawSectionControls()
{
   const float y = GetCanvasYOffset() - 17;
   mSectionSlider->SetPosition(4, y);
   mLoopSectionCheckbox->SetPosition(119, y);
   mSectionSlider->Draw();
   mLoopSectionCheckbox->Draw();
}

//Sections are numbered from 1. 0 is the part of the canvas before the first one.
std::string SongCanvas::GetSectionLabel(int number) const
{
   std::lock_guard lock(mAudioStateMutex);
   if (number <= 0 || number > static_cast<int>(mSections.size()))
      return mSections.empty() ? "no section" : "start";
   return ofToString(number) + " " + mSections[number - 1].name;
}

//The section holding a position, in measures from the start of the canvas. -1 before the first one.
int SongCanvas::GetSectionAt(double measure) const
{
   int found = -1;
   for (int i = 0; i < static_cast<int>(mSections.size()); ++i)
   {
      if (mSections[i].bar <= measure + kMeasureSnapTolerance)
         found = i;
   }
   return found;
}

//A section lasts until the next one. The last one lasts until the end of the canvas.
int SongCanvas::GetSectionEnd(int index) const
{
   if (index + 1 < static_cast<int>(mSections.size()))
      return mSections[index + 1].bar;
   return std::max(static_cast<int>(GetCanvasLengthInMeasures()), mSections[index].bar + 1);
}

//What playback loops around: the section holding the playhead if "loop section" is ticked, else the loop region.
void SongCanvas::UpdatePlaybackLoop(double playheadMeasure)
{
   mPlaybackLoopStart = mCanvas->mLoopStart;
   mPlaybackLoopEnd = mCanvas->mLoopEnd;
   mLoopingSection = false;
   const int section = mLoopSection ? GetSectionAt(playheadMeasure) : -1;
   if (section == -1 || mSections[section].bar >= GetCanvasLengthInMeasures())
      return;
   mPlaybackLoopStart = mSections[section].bar;
   mPlaybackLoopEnd = std::min<float>(GetSectionEnd(section), GetCanvasLengthInMeasures());
   mLoopingSection = true;
}

//The start of the section being looped, or else of the loop region.
float SongCanvas::GetResetMeasure() const
{
   std::lock_guard lock(mAudioStateMutex);
   const int section = mLoopSection ? GetSectionAt(mLocalMode ? mTime : mTime - mMeasureStart) : -1;
   return section == -1 ? mCanvas->mLoopStart : mSections[section].bar;
}

void SongCanvas::JumpToSection(int number)
{
   std::lock_guard lock(mAudioStateMutex);
   const int bar = number <= 0 || number > static_cast<int>(mSections.size()) ? 0 : mSections[number - 1].bar;
   if (!mLocalMode)
   {
      //A loop jump may already be queued, which would pull the playhead back.
      TheTransport->CancelQueuedMeasure();
      mLoopQueued = false;
      mTime = mMeasureStart + bar;
      TheTransport->SetMeasureTime(mTime);
   }
   else
   {
      mTime = bar;
      if (mLocalSynced && mOnEndMeasure == enumOEMLoop)
      {
         mLocalSynced = false;
         mSyncButton->SetEnabled(true);
      }
   }
}

//Keeps the slider on the section being played. Runs on the UI thread.
void SongCanvas::PollSections()
{
   std::lock_guard lock(mAudioStateMutex);
   const int count = static_cast<int>(mSections.size());
   //There is nothing before the first section when it is at the very start.
   mSectionSlider->SetExtents(count > 0 && mSections[0].bar == 0 ? 1 : 0, count);
   if (!mSectionSlider->IsMouseDown())
      mSectionNumber = GetSectionAt(mLocalMode ? mTime : mTime - mMeasureStart) + 1;

   //Clicking elsewhere gives up on renaming.
   if (mSectionNameEntry->IsShowing() && IKeyboardFocusListener::GetActiveKeyboardFocus() != mSectionNameEntry)
      CloseSectionNameEntry();
}

float SongCanvas::GetMeasureX(double measure) const
{
   return mCanvas->GetPosition(true).x + ofMap(measure, mCanvas->mViewStart, mCanvas->mViewEnd, 0, mCanvas->GetWidth());
}

//The name tag of a marker on the measure bar, empty when it is out of view.
ofRectangle SongCanvas::GetSectionTagRect(int index) const
{
   const float left = GetMeasureX(mSections[index].bar);
   const float canvasLeft = mCanvas->GetPosition(true).x;
   const float canvasRight = canvasLeft + mCanvas->GetWidth();
   if (left < canvasLeft - 1 || left >= canvasRight - 4)
      return ofRectangle(0, 0, 0, 0);
   float right = std::min(left + GetStringWidth(mSections[index].name, kSectionTextSize) + kSectionHandleWidth + 6, canvasRight);
   if (index + 1 < static_cast<int>(mSections.size()))
      right = std::min(right, GetMeasureX(mSections[index + 1].bar) - 1);
   return ofRectangle(left, mCanvas->GetPosition(true).y - 15, std::max(right - left, 4.0f), 14);
}

int SongCanvas::GetSectionTagAt(float x, float y) const
{
   for (int i = 0; i < static_cast<int>(mSections.size()); ++i)
   {
      const ofRectangle tag = GetSectionTagRect(i);
      if (tag.width > 0 && tag.contains(x, y))
         return i;
   }
   return -1;
}

void SongCanvas::DrawSections(float canvasFoot)
{
   std::lock_guard lock(mAudioStateMutex);
   ofPushStyle();
   ofFill();
   const ofColor marker(255, 200, 0);
   for (int i = 0; i < static_cast<int>(mSections.size()); ++i)
   {
      const ofRectangle tag = GetSectionTagRect(i);
      if (tag.width <= 0)
         continue;
      ofSetColor(marker, 70);
      ofLine(tag.x, mCanvas->GetPosition(true).y, tag.x, canvasFoot);
      ofSetColor(40, 32, 0, 220);
      ofRect(tag, 2);
      ofSetColor(marker);
      ofRect(tag.x, tag.y, std::min(tag.width, kSectionHandleWidth), tag.height, 1);
      std::string name = mSections[i].name;
      while (!name.empty() && GetStringWidth(name, kSectionTextSize) > tag.width - kSectionHandleWidth - 4)
         name.pop_back();
      DrawTextNormal(name, tag.x + kSectionHandleWidth + 3, tag.y + 11, kSectionTextSize);
   }
   ofPopStyle();
   mSectionNameEntry->Draw();
}

//Dragging the handle of a marker moves it, and clicking it jumps there. Right-clicking the bar opens a menu.
bool SongCanvas::SectionsClicked(float x, float y, bool right)
{
   std::lock_guard lock(mAudioStateMutex);
   if (!mMeasureSlider->GetRect(true).contains(x, y) || (mSectionNameEntry->IsShowing() && mSectionNameEntry->GetRect(true).contains(x, y)))
      return false;

   int section = GetSectionTagAt(x, y);
   if (!right)
   {
      //Anywhere else, the measure bar moves the playhead as usual.
      if (section == -1 || x > GetSectionTagRect(section).x + kSectionHandleWidth)
         return false;
      mDraggedSection = section;
      mSectionDragged = false;
      mSectionPressX = x;
      return true;
   }

   const float canvasLeft = mCanvas->GetPosition(true).x;
   const double measure = ofMap(x - canvasLeft, 0, mCanvas->GetWidth(), mCanvas->mViewStart, mCanvas->mViewEnd);
   const int bar = std::max(0, static_cast<int>(std::floor(measure)));
   for (int i = 0; i < static_cast<int>(mSections.size()); ++i)
   {
      if (section == -1 && mSections[i].bar == bar)
         section = i;
   }

   mSectionDropdown->Clear();
   if (section == -1)
   {
      mSectionDropdown->AddLabel("add section at bar " + ofToString((mLocalMode ? 0 : mMeasureStart) + bar), kAddSection);
   }
   else
   {
      mSectionDropdown->AddLabel("rename \"" + mSections[section].name + "\"", kRenameSection);
      mSectionDropdown->AddLabel("delete \"" + mSections[section].name + "\"", kDeleteSection);
   }
   mSectionMenuTarget = section;
   mSectionMenuBar = bar;
   mSectionMenuChoice = -1;
   mSectionDropdown->SetPosition(x, y);
   mSectionDropdown->OnClicked(1, 1, false);
   mSectionDropdown->SetPosition(-2000, -2000);
   return true;
}

void SongCanvas::SectionMenuChosen()
{
   std::lock_guard lock(mAudioStateMutex);
   if (mSectionMenuChoice == kAddSection)
   {
      auto after = mSections.begin();
      while (after != mSections.end() && after->bar < mSectionMenuBar)
         ++after;
      const int index = static_cast<int>(after - mSections.begin());
      mSections.insert(after, SongCanvasSection{ mSectionMenuBar, "section" });
      OpenSectionNameEntry(index);
      return;
   }
   if (mSectionMenuTarget < 0 || mSectionMenuTarget >= static_cast<int>(mSections.size()))
      return;
   if (mSectionMenuChoice == kRenameSection)
      OpenSectionNameEntry(mSectionMenuTarget);
   else if (mSectionMenuChoice == kDeleteSection)
      mSections.erase(mSections.begin() + mSectionMenuTarget);
}

void SongCanvas::OpenSectionNameEntry(int index)
{
   mRenamedSection = index;
   mSectionName = mSections[index].name;
   const ofRectangle tag = GetSectionTagRect(index);
   mSectionNameEntry->SetPosition(tag.width > 0 ? tag.x : mCanvas->GetPosition(true).x, mCanvas->GetPosition(true).y - 16);
   mSectionNameEntry->SetShowing(true);
   mSectionNameEntry->SetText(mSectionName);
   mSectionNameEntry->UpdateDisplayString();
   mSectionNameEntry->SelectAll();
   mSectionNameEntry->MakeActiveTextEntry(false);
}

void SongCanvas::CloseSectionNameEntry()
{
   mRenamedSection = -1;
   mSectionNameEntry->SetShowing(false);
   mSectionNameEntry->SetPosition(-500, -500);
}

void SongCanvas::SectionNameEntered()
{
   std::lock_guard lock(mAudioStateMutex);
   if (mRenamedSection >= 0 && mRenamedSection < static_cast<int>(mSections.size()))
   {
      //Lowercase letters take less room.
      std::string name = std::string(mSectionNameEntry->GetText()).substr(0, kMaxSectionNameLength);
      std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c)
                     {
                        return static_cast<char>(std::tolower(c));
                     });
      mSections[mRenamedSection].name = name;
   }
   CloseSectionNameEntry();
}

//Moves a dragged marker bar by bar, without passing its neighbours.
void SongCanvas::DragSection(float x)
{
   std::lock_guard lock(mAudioStateMutex);
   if (mDraggedSection < 0 || mDraggedSection >= static_cast<int>(mSections.size()))
      return;
   mSectionDragged = mSectionDragged || std::abs(x - mSectionPressX) > 3;
   if (!mSectionDragged)
      return;

   const float canvasLeft = mCanvas->GetPosition(true).x;
   const double measure = ofMap(x - canvasLeft, 0, mCanvas->GetWidth(), mCanvas->mViewStart, mCanvas->mViewEnd);
   const int lowest = mDraggedSection > 0 ? mSections[mDraggedSection - 1].bar + 1 : 0;
   int highest = static_cast<int>(GetCanvasLengthInMeasures()) - 1;
   if (mDraggedSection + 1 < static_cast<int>(mSections.size()))
      highest = mSections[mDraggedSection + 1].bar - 1;
   mSections[mDraggedSection].bar = std::clamp(static_cast<int>(std::round(measure)), lowest, std::max(lowest, highest));
}

void SongCanvas::ReleaseSection()
{
   if (mDraggedSection == -1)
      return;
   if (!mSectionDragged)
      JumpToSection(mDraggedSection + 1);
   mDraggedSection = -1;
}

void SongCanvas::SaveSections(FileStreamOut& out)
{
   out << mLoopSection;
   out << static_cast<int>(mSections.size());
   for (const auto& section : mSections)
   {
      out << section.bar;
      out << section.name;
   }
}

void SongCanvas::LoadSections(FileStreamIn& in)
{
   in >> mLoopSection;
   int count;
   in >> count;
   mSections.resize(count);
   for (auto& section : mSections)
   {
      in >> section.bar;
      in >> section.name;
   }
}
