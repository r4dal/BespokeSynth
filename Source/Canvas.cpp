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
//  Canvas.cpp
//  Bespoke
//
//  Created by Ryan Challinor on 12/29/14.
//
//

#include "Canvas.h"
#include "CanvasControls.h"
#include "CanvasElement.h"
#include "FileStream.h"
#include "ModularSynth.h"
#include "PatchCableSource.h"
#include "Scale.h"
#include "Snapshots.h"

Canvas::Canvas(IDrawableModule* parent, int x, int y, int w, int h, float length, int rows, int cols, CreateCanvasElementFn elementCreator)
: mWidth(w)
, mHeight(h)
, mLength(length)
, mNumRows(rows)
, mNumCols(cols)
, mViewEnd(length)
, mLoopEnd(length)
, mElementCreator(elementCreator)
, mNumVisibleRows(rows)
{
   SetName("canvas");
   SetPosition(x, y);
   SetParent(parent);

   for (size_t i = 0; i < mRowColors.size(); ++i)
      mRowColors[i] = ofColor(200, 200, 200, 70);
}
Canvas::Canvas(ICanvasListener* parent, int x, int y, int w, int h, float length, int rows, int cols, CreateCanvasElementFnWithArgs elementCreator)
: Canvas(dynamic_cast<IDrawableModule*>(parent), x, y, w, h, length, rows, cols, static_cast<CreateCanvasElementFn>(nullptr)) //Ark: Casting a nullptr to a function is peak C++ and I love it.
{
   mElementCreatorWArgs = elementCreator;
}

Canvas::~Canvas()
{
   for (int i = 0; i < mElements.size(); ++i)
      delete mElements[i];
}

void Canvas::Render()
{
   ofPushMatrix();
   ofTranslate(mX, mY);
   ofPushStyle();
   ofSetLineWidth(.5f);
   float w, h;
   GetDimensions(w, h);
   ofNoFill();
   ofRect(0, 0, mWidth, mHeight, 0);
   ofRect(0, 0, GetWidth(), GetHeight(), 0);

   ofPushStyle();
   ofFill();
   const float rowHeight = GetHeight() / GetNumVisibleRows();
   for (int i = 0; i < GetNumVisibleRows(); ++i)
   {
      int row = mRowOffset + i;
      if (row >= 0 && row < mRowColors.size())
         ofSetColorGradient(mRowColors[row], ofColor::lerp(mRowColors[row], ofColor::clear, .1f), ofVec2f(0, i * rowHeight + rowHeight * 0.0f), ofVec2f(0, i * rowHeight + rowHeight));
      ofRect(0, i * rowHeight, GetWidth(), rowHeight, 0);
   }
   ofPopStyle();

   for (int i = 0; i < GetNumCols(); ++i)
   {
      float pos = ofMap(float(i) / GetNumCols(), mViewStart / mLength, mViewEnd / mLength, 0, 1) * GetWidth();
      if (pos >= 0 && pos < GetWidth())
      {
         ofPushStyle();
         if (mMajorColumnInterval != -1 && i % mMajorColumnInterval == 0)
            ofSetColor(mMajorColumnColour);
         else if (!mDefaultMinorColumnColour)
            ofSetColor(mMinorColumnColour);
         ofLine(pos, 0, pos, GetHeight());
         ofPopStyle();
      }
   }

   for (int i = 0; i < mElements.size(); ++i)
   {
      //ofMap(GetStart() + offset,mCanvas->mStart/mCanvas->GetLength(),mCanvas->mEnd/mCanvas->GetLength(),0,1,clamp)
      bool visibleOnCanvas = mElements[i]->mRow >= mRowOffset && mElements[i]->mRow < mRowOffset + GetNumVisibleRows() &&
                             mElements[i]->GetStart() <= mViewEnd / GetLength() && mElements[i]->GetEnd() >= mViewStart / GetLength();
      if (visibleOnCanvas)
      {
         ofVec2f offset(0, 0);
         if (mClick && mClickedElement != nullptr && mElements[i]->GetHighlighted() && mDragEnd == kHighlightEnd_None)
            offset = (ofVec2f(TheSynth->GetRawMouseX(), TheSynth->GetRawMouseY()) - mClickedElementStartMousePos) / gDrawScale;
         mElements[i]->Draw(offset);
      }

      if (!visibleOnCanvas)
         mElements[i]->DrawOffscreen();
   }

   if (mDragSelecting)
   {
      ofPushStyle();
      ofSetColor(255, 255, 255);
      ofRect(mDragSelectRect);
      ofPopStyle();
   }

   if (GetKeyModifiers() & kModifier_Shift) //We're pressing shift which allows the placement of elements. Let's draw a subtle guide.
   {
      if (mHoverCoord.col >= 0 && mAllowElementPlacement && !mClick && mElementPlaceHintSizeMultiplier != 0 && mCurrentHoveredElement == nullptr) //Valid and allowed.
      {
         ofPushStyle();
         ofVec2f lXV = GetColumnX(mHoverCoord.col);
         ofVec2f lYV = GetRowY(mHoverCoord.row);
         lXV.y = (lXV.y - lXV.x) * mElementPlaceHintSizeMultiplier + lXV.x;
         ofFill();
         float grad1 = lXV.x;
         float grad2 = lXV.y - (lXV.y - lXV.x) * 0.0f;
         ofSetColorGradient({ 255, 255, 255, 23 }, ofColor::clear, { grad1, 0 }, { grad2, 0 });
         //ofSetColor(ofColor::white);
         ofRect({ lXV.x, lYV.x, (lXV.y - lXV.x), lYV.y - lYV.x }, 0);
         ofPopStyle();
      }
   }


   float pos = ofMap(mCursorPos, mViewStart / mLength, mViewEnd / mLength, 0, 1) * GetWidth();
   if (pos >= 0 && pos < GetWidth())
   {
      ofPushStyle();
      ofSetColor(0, 255, 0);
      ofLine(pos, 0, pos, GetHeight());
      ofPopStyle();
   }

   /* Debug hover code.
    ofPushStyle();
    ofSetColor(255, 255, 55);
    DrawTextNormal("col=" + ofToString(mHoverCoord.col) + " row=" + ofToString(mHoverCoord.row), 5, GetHeight() - 20);
    ofPopStyle();*/

   ofPopStyle();
   ofPopMatrix();
}

void Canvas::AddElement(CanvasElement* element)
{
   mElements.push_back(element);
}

void Canvas::RemoveElement(CanvasElement* element)
{
   if (mListener)
      mListener->ElementRemoved(element);
   RemoveFromVector(element, mElements, !K(fail));
   //delete element; TODO(Ryan) figure out how to delete without messing up stuff accessing data from other thread
}

void Canvas::SelectElement(CanvasElement* element)
{
   bool commandHeld = GetKeyModifiers() & kModifier_Command;

   if (!commandHeld)
   {
      mClickedElement = element;
      if (mControls)
         mControls->SetElement(element);

      if (element && element->GetHighlighted())
         return;
   }

   for (int i = 0; i < mElements.size(); ++i)
   {
      if (mElements[i] == element)
      {
         if (commandHeld)
            mElements[i]->SetHighlight(!mElements[i]->GetHighlighted());
         else
            mElements[i]->SetHighlight(true);
      }
      else
      {
         if (!commandHeld)
            mElements[i]->SetHighlight(false);
      }
   }
}

void Canvas::SelectElements(std::vector<CanvasElement*> elements)
{
   bool commandHeld = GetKeyModifiers() & kModifier_Command;
   if (mControls)
      mControls->SetElement(elements.empty() ? nullptr : elements[0]);

   for (int i = 0; i < mElements.size(); ++i)
   {
      if (VectorContains(mElements[i], elements))
      {
         if (commandHeld)
            mElements[i]->SetHighlight(!mElements[i]->GetHighlighted());
         else
            mElements[i]->SetHighlight(true);
      }
      else
      {
         if (!commandHeld)
            mElements[i]->SetHighlight(false);
      }
   }
}

ofVec2f Canvas::RescaleForZoom(float x, float y) const
{
   return ofVec2f(ofMap(x / mWidth, 0, 1, mViewStart, mViewEnd) * mWidth, y);
}

bool Canvas::IsOnElement(CanvasElement* element, float x, float y) const
{
   return element->GetRect(true, false).contains(x, y) || (mWrap && element->GetRect(true, true).contains(x, y));
}

bool Canvas::IsElementDragging() const
{
   if (!mClickedElement || !mClick)
      return false;
   return true;
}
bool Canvas::IsRowVisible(int row) const
{
   return row >= mRowOffset && row < mRowOffset + GetNumVisibleRows();
}

void Canvas::OnClicked(float x, float y, bool right)
{
   if (!right && mListener && mListener->CanvasPressed(this, x, y))
      return;

   if (right && mListener)
   {
      for (int i = (int)mElements.size() - 1; i >= 0; --i)
      {
         if (IsOnElement(mElements[i], x, y))
         {
            if (mListener->CanvasElementRightClicked(mElements[i], x, y))
               return;
            break;
         }
      }
   }

   mClick = true;
   mHasDuplicatedThisDrag = false;

   if (mHighlightEnd != kHighlightEnd_None)
   {
      mDragEnd = mHighlightEnd;
      mClickedElement = mHighlightEndElement;
      //Resizing applies to the selection, so an unselected element becomes the selection.
      if (!mClickedElement->GetHighlighted())
      {
         for (auto* element : mElements)
            element->SetHighlight(element == mClickedElement);
         if (mControls)
            mControls->SetElement(mClickedElement);
      }
   }
   else
   {
      bool clickedElement = false;
      for (int i = (int)mElements.size() - 1; i >= 0; --i)
      {
         if (IsOnElement(mElements[i], x, y))
         {
            SelectElement(mElements[i]);
            clickedElement = true;
            if (mListener)
               mListener->CanvasElementClicked(mElements[i]);
            if (mClickedElement)
               mClickedElementStartMousePos.set(TheSynth->GetRawMouseX(), TheSynth->GetRawMouseY());

            break;
         }
      }
      if (clickedElement == false)
      {
         SelectElement(nullptr);

         if (GetKeyModifiers() & kModifier_Shift)
         {
            if (mAllowElementPlacement)
            {
               CanvasCoord coord = GetCoordAt(x, y);
               CanvasElement* element;
               if (mElementCreatorWArgs)
               {
                  int args = 0;
                  args = mListener->GetElementFactoryArgs();
                  assert(args != -1); //An extended factory requires a non-default argument for safety (save/load) related reasons.
                  element = CreateElement(coord.col, coord.row, args);
                  element->mFactoryArgs = args;
               }
               else
               {
                  element = CreateElement(coord.col, coord.row);
               }
               AddElement(element);
               SelectElement(element);
               mHasDuplicatedThisDrag = true; //to prevent a duplicate from being made
               mClickedElementStartMousePos.set(TheSynth->GetRawMouseX(), TheSynth->GetRawMouseY());
            }
            else
            {
               if (mListener)
                  mListener->CanvasElementAdditionSuppressed(x, y);
            }
         }
         else if (GetKeyModifiers() & kModifier_Alt)
         {
            mDragCanvasMoving = true;
            mDragCanvasStartMousePos.set(TheSynth->GetRawMouseX(), TheSynth->GetRawMouseY());
            mDragCanvasStartCanvasPos.set(mViewStart, mRowOffset);
         }
         else if (GetKeyModifiers() & kModifier_Command)
         {
            mDragCanvasZooming = true;
            mDragCanvasStartMousePos.set(x, y);
            mDragCanvasStartCanvasPos.set(ofMap(x, 0, mWidth, mViewStart, mViewEnd), ofMap(y, 0, mHeight, mRowOffset, mRowOffset + mNumVisibleRows));
            mDragZoomStartDimensions.set(mViewEnd - mViewStart, mNumVisibleRows);
         }
         else
         {
            mDragSelecting = true;
            mDragSelectRect.set(x, y, 1, 1);
         }
      }
   }

   if (mListener)
      mListener->CanvasUpdated(this);
}

float Canvas::QuantizeToGrid(float input) const
{
   float col = int(input * GetNumCols() + .5f);
   return col / GetNumCols();
}
float Canvas::QuantizeToGridMin(float input) const
{
   float col = int(input * GetLength() * mMinimumSnappingInterval + .5f);
   return col / (GetLength() * mMinimumSnappingInterval);
}

bool Canvas::CanBeTargetedBy(PatchCableSource* source) const
{
   return source->GetConnectionType() == kConnectionType_UIControl && dynamic_cast<Snapshots*>(source->GetOwner()) != nullptr;
}

bool Canvas::MouseMoved(float x, float y)
{
   CheckHover(x, y);

   bool quantize = GetKeyModifiers() & kModifier_Command;
   bool freeRescale = GetKeyModifiers() & kModifier_Alt;
   if (mInvertDragSnapBehavior)
      quantize = !quantize;

   if (mDragEnd != kHighlightEnd_None)
   {
      ofVec2f scaled = RescaleForZoom(x, y);
      if (mDragEnd == kHighlightEnd_Start)
      {
         float oldStart = mClickedElement->GetStart();
         float newStart = scaled.x / GetWidth() / mLength;
         float startDelta = newStart - oldStart;
         for (auto* element : mElements)
         {
            if (element->GetHighlighted())
            {
               float start = element->GetStart() + startDelta;
               float quantOver = element->DragQuantizationOverride(start, 1);
               if (quantOver == -1.0f)
               {
                  if (quantize)
                     start = QuantizeToGrid(start);
                  else
                  {
                     if (!freeRescale && mMinimumSnappingInterval > 0)
                        start = QuantizeToGridMin(start);
                  }
               }
               else
               {
                  start = quantOver;
               }
               start = element->ConstrainResize(start, true);
               element->SetStart(start, false);
            }
         }
      }
      if (mDragEnd == kHighlightEnd_End)
      {
         float oldEnd = mClickedElement->GetEnd();
         float newEnd = scaled.x / GetWidth() / mLength;
         float endDelta = newEnd - oldEnd;
         for (auto* element : mElements)
         {
            if (element->GetHighlighted())
            {
               float end = element->GetEnd() + endDelta;
               float quantOver = element->DragQuantizationOverride(end, 1);
               if (quantOver == -1.0f)
               {
                  if (quantize)
                     end = QuantizeToGrid(end);
                  else
                  {
                     if (!freeRescale && mMinimumSnappingInterval > 0)
                        end = QuantizeToGridMin(end);
                  }
               }
               else
               {
                  end = quantOver;
               }
               end = element->ConstrainResize(end, false);
               element->SetEnd(end);
            }
         }
      }
      return true;
   }

   if (x >= 0 && x < mWidth && y >= 0 && y < mHeight)
   {
      mHoverCoord = GetCoordAt(x, y);

      mCurrentHoveredElement = nullptr;
      for (int i = static_cast<int>(mElements.size()) - 1; i >= 0; --i)
      {
         //Probably not very fast for HUGE canvas, but it's fine.
         if (IsOnElement(mElements[i], x, y))
         {
            mCurrentHoveredElement = mElements[i];
            break;
         }
      }

      if (mClick)
      {
         if (mClickedElement != nullptr)
         {
            ofVec2f dragOffset = (ofVec2f(TheSynth->GetRawMouseX(), TheSynth->GetRawMouseY()) - mClickedElementStartMousePos) / gDrawScale;

            if (GetKeyModifiers() & kModifier_Shift && !mHasDuplicatedThisDrag && dragOffset.distanceSquared() > 9)
            {
               mHasDuplicatedThisDrag = true;
               std::vector<CanvasElement*> newElements;
               for (auto element : mElements)
               {
                  if (element->GetHighlighted())
                     newElements.push_back(element->CreateDuplicate());
               }
               for (auto newElement : newElements)
                  mElements.push_back(newElement);
            }
         }
      }
      mHighlightEnd = kHighlightEnd_None;
      mHighlightEndElement = nullptr;
      for (auto* element : mElements)
      {
         if (element->GetHighlighted() || mResizeWithoutSelecting)
         {
            //Where edges meet, a selected element wins, then the one the cursor is inside of.
            const bool hasSelected = mHighlightEndElement != nullptr && mHighlightEndElement->GetHighlighted();
            if (!element->GetHighlighted() && hasSelected)
               continue;
            ofRectangle rect = element->GetRect(!K(clamp), !K(wrapped));
            float startX = rect.x;
            if (element->GetEnd() > 1 && mWrap)
               rect = element->GetRect(!K(clamp), K(wrapped));
            float endX = rect.x + rect.width;
            if (y >= rect.y && y < rect.y + rect.height)
            {
               const bool better = element->GetHighlighted() || mHighlightEndElement == nullptr;
               if (fabsf(startX - x) < 3 / gDrawScale && element->IsResizable() && (better || x >= startX))
               {
                  mHighlightEnd = kHighlightEnd_Start;
                  mHighlightEndElement = element;
               }
               if (fabsf(endX - x) < 3 / gDrawScale && element->IsResizable() && (better || x <= endX))
               {
                  mHighlightEnd = kHighlightEnd_End;
                  mHighlightEndElement = element;
               }
            }
         }
      }
   }
   else
   {
      mHoverCoord = CanvasCoord{ -1, -1 };
   }

   if (mDragSelecting)
   {
      mDragSelectRect.width = x - mDragSelectRect.x;
      mDragSelectRect.height = y - mDragSelectRect.y;
   }

   if (mDragCanvasMoving && (GetKeyModifiers() & kModifier_Alt))
   {

      ofVec2f mousePos(TheSynth->GetRawMouseX(), TheSynth->GetRawMouseY());
      ofVec2f delta = (mousePos - mDragCanvasStartMousePos) / gDrawScale;

      float viewLength = mViewEnd - mViewStart;
      float moveX = -delta.x / mWidth * viewLength;
      mViewStart = ofClamp(mDragCanvasStartCanvasPos.x + moveX, 0, mLength - viewLength);
      mViewEnd = mViewStart + viewLength;

      float moveY = -delta.y / mHeight * GetNumVisibleRows();
      mRowOffset = ofClamp(int(mDragCanvasStartCanvasPos.y + moveY + .5f), 0, GetNumRows() - GetNumVisibleRows());
   }
   else
   {
      mDragCanvasMoving = false;
   }

   if (mDragCanvasZooming && (GetKeyModifiers() & kModifier_Command))
   {
      ofVec2f mousePos(x, y);
      ofVec2f delta = (mousePos - mDragCanvasStartMousePos) / gDrawScale;

      {
         float originalViewLength = mDragZoomStartDimensions.x;
         float originalViewCenterX = mDragCanvasStartCanvasPos.x;
         float newViewLength = MAX((1 - delta.x / mWidth) * originalViewLength, .01f);
         mViewStart = ofClamp(originalViewCenterX - newViewLength * (mDragCanvasStartMousePos.x / mWidth), 0, mLength);
         mViewEnd = ofClamp(originalViewCenterX + newViewLength * (1 - mDragCanvasStartMousePos.x / mWidth), 0, mLength);
      }

      {
         float originalViewHeight = mDragZoomStartDimensions.y;
         float originalViewCenterY = mDragCanvasStartCanvasPos.y;
         float newViewHeight = MAX((1 + delta.y / mHeight) * originalViewHeight, .01f);
         mRowOffset = int(ofClamp(originalViewCenterY - newViewHeight * (mDragCanvasStartMousePos.y / mHeight), 0, mNumRows - 1) + .5f);
         mNumVisibleRows = int(ofClamp(originalViewCenterY + newViewHeight * (1 - mDragCanvasStartMousePos.y / mHeight), mRowOffset + 1, mNumRows) + .5f) - mRowOffset;
      }
   }
   else
   {
      mDragCanvasZooming = false;
   }

   return false;
}

void Canvas::MouseReleased()
{
   if (mClick && mClickedElement != nullptr && mDragEnd == kHighlightEnd_None)
   {
      for (auto* element : mElements)
      {
         if (element->GetHighlighted())
            element->MoveElementByDrag((ofVec2f(TheSynth->GetRawMouseX(), TheSynth->GetRawMouseY()) - mClickedElementStartMousePos) / gDrawScale);
      }

      if (mListener)
         mListener->CanvasUpdated(this);
   }

   mClick = false;
   mClickedElement = nullptr;
   mDragEnd = kHighlightEnd_None;

   if (mDragSelecting)
   {
      std::vector<CanvasElement*> selectedElements;
      for (int i = (int)mElements.size() - 1; i >= 0; --i)
      {
         if (mElements[i]->GetRect(true, false).intersects(mDragSelectRect) ||
             (mWrap && mElements[i]->GetRect(true, true).intersects(mDragSelectRect)))
         {
            selectedElements.push_back(mElements[i]);
         }
      }
      SelectElements(selectedElements);
      mDragSelecting = false;
   }

   mDragCanvasMoving = false;
   mDragCanvasZooming = false;
}

bool Canvas::MouseScrolled(float x, float y, float scrollX, float scrollY, bool isSmoothScroll, bool isInvertedScroll)
{

   if (GetKeyModifiers() & kModifier_Alt)
   {
      scrollX = scrollY;
      scrollY = 0;
   }

   if (GetKeyModifiers() & kModifier_Shift)
   {
      float canvasX, canvasY;
      float canvasXl, canvasYl;
      GetPosition(canvasX, canvasY, false);
      GetPosition(canvasXl, canvasYl, true); //Compensates for offsets added by being the child of other modules.
      canvasX -= canvasXl;
      canvasY -= canvasYl;
      ofVec2f canvasPos = ofVec2f(ofMap(x, canvasX, canvasX + GetWidth(), 0, 1),
                                  ofMap(y, canvasY, canvasY + GetHeight(), 0, 1));
      if (IsInUnitBox(canvasPos))
      {
         float zoomCenter = ofLerp(mViewStart, mViewEnd, canvasPos.x);
         float distFromStart = zoomCenter - mViewStart;
         float distFromEnd = zoomCenter - mViewEnd;

         distFromStart *= 1 - (scrollY / 50) * mZoomScrollMultiplier;
         distFromEnd *= 1 - (scrollY / 50) * mZoomScrollMultiplier;

         mViewStart = ofClamp(zoomCenter - distFromStart, 0, mLength);
         mViewEnd = ofClamp(zoomCenter - distFromEnd, 0, mLength);
         //ofLog() << mStart << " " << mEnd;
         return true;
      }
   }
   else
   {
      if (x >= GetPosition(false).x && y >= GetPosition(false).y &&
          x < GetPosition(false).x + GetWidth() && y < GetPosition(false).y + GetHeight())
      {
         mScrollVerticalPartial -= scrollY;
         int scrollWhole = int(mScrollVerticalPartial);
         mScrollVerticalPartial -= scrollWhole;
         SetRowOffset(GetRowOffset() + scrollWhole);
      }

      float slideX = (mViewEnd - mViewStart) * -scrollX / 10;
      if (slideX > 0)
         slideX = MIN(slideX, mLength - mViewEnd);
      if (slideX < 0)
         slideX = MAX(slideX, -mViewStart);
      mViewStart += slideX;
      mViewEnd += slideX;

      return true;
   }
   return false;
}

void Canvas::KeyPressed(int key, bool isRepeat)
{
   if (TheSynth->GetLastClickedModule() == GetParent() && gHoveredUIControl == this)
   {
      if (key == juce::KeyPress::backspaceKey || key == juce::KeyPress::deleteKey)
      {
         if (mControls)
            mControls->SetElement(nullptr);

         std::vector<CanvasElement*> toRemove;
         for (auto element : mElements)
         {
            if (element->GetHighlighted())
            {
               if (mCurrentHoveredElement == element)
                  mCurrentHoveredElement = nullptr;
               toRemove.push_back(element);
            }
         }
         for (auto element : toRemove)
         {
            RemoveElement(element);
         }
      }
      if (key == 'a' && GetKeyModifiers() & kModifier_Command)
      {
         for (auto* element : mElements)
            element->SetHighlight(true);
      }
      if (key == OF_KEY_LEFT || key == OF_KEY_RIGHT)
      {
         int direction = (key == OF_KEY_LEFT) ? -1 : 1;
         for (auto* element : mElements)
         {
            if (element->GetHighlighted())
               element->mCol = ofClamp(element->mCol + direction, 0, mNumCols - 1);
         }
         if (mListener)
            mListener->CanvasUpdated(this);
      }
      if (key == OF_KEY_UP || key == OF_KEY_DOWN)
      {
         int direction = (key == OF_KEY_UP) ? -1 : 1;

         if (GetKeyModifiers() == kModifier_Shift)
            direction *= TheScale->GetPitchesPerOctave();

         for (auto* element : mElements)
         {
            if (element->GetHighlighted())
               element->mRow = ofClamp(element->mRow + direction, 0, mNumRows - 1);
         }
         if (mListener)
            mListener->CanvasUpdated(this);
      }
   }
}

void Canvas::RescaleNumCols(int cols)
{
   float ratio = (float)cols / mNumCols;
   for (auto* element : mElements)
   {
      element->SetStart(element->GetStart() * ratio, true);
      element->mLength *= ratio;
   }
   mNumCols = cols;
}

void Canvas::SetRowColor(int row, ofColor color)
{
   if (row >= 0 && row <= mRowColors.size())
      mRowColors[row] = color;
}

juce::MouseCursor Canvas::GetMouseCursorType()
{
   using juce::MouseCursor;
   if (GetKeyModifiers() & kModifier_Shift)
      return MouseCursor::CopyingCursor;
   if (GetKeyModifiers() & kModifier_Alt)
      return MouseCursor::DraggingHandCursor;
   if (GetKeyModifiers() & kModifier_Command)
      return MouseCursor::IBeamCursor;
   if (mHighlightEnd == kHighlightEnd_Start)
      return MouseCursor::RightEdgeResizeCursor;
   if (mHighlightEnd == kHighlightEnd_End)
      return MouseCursor::LeftEdgeResizeCursor;
   return MouseCursor::NormalCursor;
}

CanvasElement* Canvas::GetElementAt(float pos, int row)
{
   for (int i = 0; i < mElements.size(); ++i)
   {
      if (mElements[i]->mRow == row && pos >= mElements[i]->GetStart() && pos < mElements[i]->GetEnd())
         return mElements[i];
      else if (mWrap && pos >= mElements[i]->GetStart() - mLength && pos < mElements[i]->GetEnd() - mLength)
         return mElements[i];
   }
   return nullptr;
}

void Canvas::FillElementsAt(float pos, std::vector<CanvasElement*>& elementsAt) const
{
   for (int i = 0; i < mElements.size(); ++i)
   {
      if (mElements[i]->mRow == -1 || mElements[i]->mCol == -1 || mElements[i]->mRow >= elementsAt.size())
         continue;

      bool on = false;
      if (pos >= mElements[i]->GetStart() && pos < mElements[i]->GetEnd())
         on = true;
      if (mWrap && pos >= mElements[i]->GetStart() - mLength && pos < mElements[i]->GetEnd() - mLength)
         on = true;
      if (on)
         elementsAt[mElements[i]->mRow] = mElements[i];
   }
}

void Canvas::EraseElementsAt(float pos)
{
   std::vector<CanvasElement*> toErase;
   for (int i = 0; i < mElements.size(); ++i)
   {
      if (mElements[i]->mRow == -1 || mElements[i]->mCol == -1)
         continue;

      bool on = false;
      if (pos >= mElements[i]->GetStart() && pos < mElements[i]->GetEnd())
         on = true;
      if (mWrap && pos >= mElements[i]->GetStart() - mLength && pos < mElements[i]->GetEnd() - mLength)
         on = true;
      if (on)
         toErase.push_back(mElements[i]);
   }

   for (auto* elem : toErase)
      RemoveElement(elem);
}

CanvasCoord Canvas::GetCoordAt(int x, int y) const
{
   if (x >= 0 && x < GetWidth() && y >= 0 && y < GetHeight())
   {
      int col = ofLerp(mViewStart / mLength, mViewEnd / mLength, (float)x / mWidth) * mNumCols;
      int row = (y / GetHeight()) * GetNumVisibleRows() + mRowOffset;
      return CanvasCoord(col, row);
   }
   return CanvasCoord(-1, -1);
}

void Canvas::Clear()
{
   mElements.clear();
}

namespace
{
   //The format used by the original BespokeSynth. Keep writing it, so that patches stay compatible.
   const int kSaveStateRev = 3;
   //Adds the data needed by canvases with an extended element factory, which only SongCanvas has.
   //Also accepted from any canvas on load, as earlier builds of this fork wrote it everywhere.
   const int kExtendedSaveStateRev = 5;
}

void Canvas::SaveState(FileStreamOut& out)
{
   const bool extended = mElementCreatorWArgs != nullptr;
   out << (extended ? kExtendedSaveStateRev : kSaveStateRev);

   if (extended)
      out << mLength;
   out << mNumCols;
   out << mNumRows;
   out << mNumVisibleRows;
   out << mRowOffset;
   out << mLoopStart;
   out << mLoopEnd;
   if (extended)
   {
      out << mViewStart;
      out << mViewEnd;
   }
   out << (int)mElements.size();
   for (int i = 0; i < mElements.size(); ++i)
   {
      out << mElements[i]->mCol;
      out << mElements[i]->mRow;
      if (extended)
         out << mElements[i]->mFactoryArgs;
      mElements[i]->SaveState(out);
   }
}

void Canvas::LoadState(FileStreamIn& in, bool shouldSetValue)
{
   int rev;
   in >> rev;
   LoadStateValidate(rev <= kExtendedSaveStateRev);

   if (rev >= 5)
      in >> mLength;
   in >> mNumCols;
   in >> mNumRows;
   in >> mNumVisibleRows;
   in >> mRowOffset;
   if (rev >= 3)
   {
      in >> mLoopStart;
      in >> mLoopEnd;
      if (rev >= 4)
      {
         in >> mViewStart;
         in >> mViewEnd;
      }
   }
   mElements.clear();
   int size;
   in >> size;
   for (int i = 0; i < size; ++i)
   {
      int col = 0, row = 0, args = 0;
      if (rev >= 2)
      {
         in >> col;
         in >> row;
         if (rev >= 4)
         {
            in >> args;
         }
      }
      CanvasElement* element;
      if (mElementCreator)
         element = mElementCreator(this, col, row);
      else
      {
         element = mElementCreatorWArgs(this, col, row, args);
         element->mFactoryArgs = args;
      }
      element->LoadState(in);
      mElements.push_back(element);
   }
}
