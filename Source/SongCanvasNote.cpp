#include "SongCanvasNote.h"
#include "CanvasElement.h"
#include "SongCanvas.h"
#include "SongCanvasRackSampler.h"

SongCanvasNote::SongCanvasNote(Canvas* canvas, int col, int row, float offset, float length)
: CanvasElement(canvas, col, row, offset, length)
{
   mLength *= 4;
   mSongCanvas = static_cast<SongCanvas*>(canvas->GetListener());
}
SongCanvasNote::SongCanvasNote(Canvas* canvas)
: CanvasElement(canvas, 0, 0, 0, 4)
{
   mLength *= 4;
   mSongCanvas = static_cast<SongCanvas*>(canvas->GetListener());
}

void SongCanvasNote::SetupBase(SongCanvasRackElement* templateElement)
{
   if (templateElement == nullptr) //A damaged save, SongCanvas removes such clips after loading.
      return;
   mName = templateElement->GetName();
   mNameCache = *mName;
   mRackPart = templateElement;
   mRackParentID = mRackPart->mInternalRackID;
   mRackPart->SetupCanvasPart(this);
   mIndex = mSongCanvas->GetNewCanvasElementId();
}
//Factory!
CanvasElement* SongCanvasNote::Create(Canvas* canvas, int col, int row, int args)
{
   SongCanvasNote* element;
   if (args == 1)
      element = new SongCanvasNoteSampler(canvas, col, row, 0, 1);
   else
      element = new SongCanvasNote(canvas, col, row, 0, 1);

   //Set up once fully constructed: racks rely on the derived note type.
   element->mSongCanvas->SetupCanvasElement(element);
   return element;
}

//Default duplicator, override for new effects.
//Note: Replacing this with serialization style, save/load would be better (since it would reuse save/load code), but I dunno how it works yet <>P.
CanvasElement* SongCanvasNote::CreateDuplicate() const
{
   SongCanvasNote* element = new SongCanvasNote(mCanvas);
   element->mCol = mCol;
   element->mRow = mRow;
   element->mOffset = mOffset;
   element->mLength = mLength;
   element->mFactoryArgs = mFactoryArgs;
   element->mLoopStartBar = mLoopStartBar;
   element->mMuted = mMuted;
   element->mFadeIn = mFadeIn;
   element->mFadeOut = mFadeOut;
   element->mFadeInPoint = mFadeInPoint;
   element->mFadeInShape = mFadeInShape;
   element->mFadeOutPoint = mFadeOutPoint;
   element->mFadeOutShape = mFadeOutShape;
   element->SetupBase(mRackPart);
   return element;
}

void SongCanvasNote::DrawContents(bool clamp, bool wrapped, ofVec2f offset)
{
   ofPushStyle();
   ofFill();

   ofRectangle rect = GetRect(clamp, wrapped, offset);
   float fullHeight = rect.height;
   rect.height *= 0.95;
   rect.y += (fullHeight - rect.height) * .5f;
   mBufferedRect = rect;
   if (rect.width > 0)
   {
      const ofRectangle fullRect = GetRect(false, wrapped, offset);
      if (fullRect.width > 0)
      {
         mVisibleStart = ofClamp((rect.x - fullRect.x) / fullRect.width, 0, 1);
         mVisibleEnd = ofClamp((rect.x + rect.width - fullRect.x) / fullRect.width, 0, 1);
      }
      float addedTextYOffset = 0;
      bool isActive = mSongCanvas->IsEnabled() && mSongCanvas->IsLayerActive(mRow) && !mMuted;
      bool isPlaying = isActive && mSongCanvas->IsCanvasElementActive(this);
      bool isHovered = mCanvas->GetElementHovered() == this;
      float colourMul = 1;
      int eDiv = 1; //Enabled Divisor
      if (isHovered)
         colourMul += 0.15f;
      if (!isActive)
         colourMul -= 0.5f;
      auto colA1 = ofColor(MIN(255, mCurrentColor.r * colourMul), MIN(255, mCurrentColor.g * colourMul), MIN(255, mCurrentColor.b * colourMul));
      auto colA2 = ofColor(MIN(255, mCurrentColorGrad.r * colourMul), MIN(255, mCurrentColorGrad.g * colourMul), MIN(255, mCurrentColorGrad.b * colourMul));
      if (isActive)
         ofSetColorGradient(colA2, colA1, ofVec2f(rect.width / 2, rect.y + rect.height * 0.66), ofVec2f(rect.width / 2, rect.y + rect.height));
      else
      {
         eDiv = 2;
         ofSetColorGradient(colA2, colA1, ofVec2f(ofLerp(rect.getMinX(), rect.getMaxX(), .5f), rect.y), ofVec2f(rect.getMaxX(), rect.y));
      }
      //ofSetColor(mCurrentColor);
      ofRect(rect, 2);

      //While a clip plays its whole body lights up, so it stands out at a glance.
      mPlayGlow = SongCanvasRackElement::StepPlayGlow(mPlayGlow, isPlaying);
      const float playGlow = mPlayGlow;
      if (playGlow > 0)
      {
         ofColor lit = ofColor::lerp(mCurrentColor, ofColor::white, 0.2f);
         ofSetColor(lit.r, lit.g, lit.b, 110 * playGlow);
         ofRect(rect, 2);
      }

      //Draw unique rack based graphics for the canvas element
      mRackPart->DrawCanvasNoteGraphics(this, rect);

      if (mMuted)
      {
         ofSetColor(65, 65, 65, 190);
         ofRect(rect, 2);
      }

      if (mDarkText && !mMuted)
         ofSetColor(ofColor(25, 25, 25));
      else if (isActive)
         ofSetColor(ofColor::white);
      else
         ofSetColor(ofColor(125, 125, 125));


      if (isPlaying)
      {
         if (mRenderActivateHighlight <= 0)
         {
            mGlobalTimeActivated = SC_ANIMATE_SIN_VALUE - 7.0f;
            mRenderActivateHighlight = 0.8f;
         }
      }

      if (mRenderActivateHighlight > 0)
      {
         mRenderActivateHighlight -= ofGetDeltaTime() * 2.0f;

         if (isPlaying)
         {
            mRenderActivateHighlight = MAX(0.5f, mRenderActivateHighlight);
         }

         mSongCanvas->RequestPostCanvasDrawCall(this);
      }


      if (isHovered && !mHighlighted)
      { /*
         ofPushStyle();
         ofSetColor(ofColor(255,255,255,40));
         ofNoFill();
         ofSetLineWidth(1);
         ofRect(rect,2);
         ofPopStyle();*/
      }


      //If the name differs, redo the size calcs.
      if (mNameCache != *mName)
      {
         mNameCache = *mName;
         mCachedNameSize = -1;
      }
      if (mCachedNameSize != rect.width)
      {
         float maxTextSize = rect.width - 8;
         mDisplayName = mNameCache;
         short alt = 0;

         while (GetStringWidth(mDisplayName, 9) > maxTextSize)
         {
            alt = 1;
            if (mDisplayName.find("Part ") != std::string::npos)
            {
               mDisplayName.erase(0, 5);
               if (rect.width > 18)
                  alt = 2;
               else
                  alt = 0;
               break;
            }
            mDisplayName.resize(mDisplayName.size() - 1);
            if (mDisplayName.empty())
            {
               mDisplayName = "";
               break;
            }
         }
         if (alt == 1)
            mDisplayName += "...";
         else if (alt == 2)
            mDisplayName = "..." + mDisplayName;
         if (rect.width < 12)
         {
            mDisplayName = "";
         }
         mCachedNameSize = rect.width;
      }
      DrawTextNormal(mDisplayName, rect.x + mTextDrawXOffset, rect.y + 9 + addedTextYOffset, 9);

      if (!mRackPart->IsRackEnabled())
      {
         ofSetColor(0, 0, 0, 125);
         ofFill();
         ofRect(rect, 2);
      }

      //The canvas only outlines the selection while the mouse is over it. Keep showing it elsewhere.
      if (mHighlighted && mCanvas != gHoveredUIControl)
      {
         ofNoFill();
         ofSetColor(255, 200, 0);
         ofSetLineWidth(.75f);
         ofRect(GetRect(clamp, wrapped, offset), 0);
      }
   }


   ofPopStyle();
}

void SongCanvasNote::LateDraw() const
{
   ofPushStyle();

   const float glow = mPlayGlow;
   const ofColor bright = ofColor::lerp(mCurrentColor, ofColor::white, 0.3f);
   const float rackExcite = mRackPart->GetExciteValue();

   auto canvasPos = mCanvas->GetPosition(true);
   ofRectangle bounceRect = mBufferedRect;
   bounceRect.x += canvasPos.x;
   bounceRect.y += canvasPos.y;

   ofNoFill();
   const float pulse = std::abs(std::sin((SC_ANIMATE_SIN_VALUE - mGlobalTimeActivated) * 0.1f));
   ofSetLineWidth(std::min(1.8f, (0.6f + pulse * 0.5f + rackExcite * 0.6f) * glow));
   ofSetColor(bright.r, bright.g, bright.b, 255 * glow);
   ofRect(ofRectangle(bounceRect).grow(0.75f), 2);

   ofPopStyle();
}

void SongCanvasNote::GetFades(double clipLength, double& fadeIn, double& fadeOut) const
{
   fadeIn = std::clamp(mFadeIn, 0.0, std::max(clipLength, 0.0));
   fadeOut = std::clamp(mFadeOut, 0.0, std::max(clipLength - fadeIn, 0.0));
}

double SongCanvasNote::ShapeFade(double progress, double point, double shape)
{
   progress = std::clamp(progress, 0.0, 1.0);
   point = std::clamp(point, kMinFadePoint, kMaxFadePoint);
   shape = std::clamp(shape, 0.0, 1.0);

   //A smooth curve through (0, 0), the chosen point and (1, 1) that only ever rises (monotone cubic).
   const double width0 = point;
   const double width1 = 1 - point;
   const double rise0 = shape / width0;
   const double rise1 = (1 - shape) / width1;
   const double weight0 = 2 * width1 + width0;
   const double weight1 = width1 + 2 * width0;
   //With the level at the very bottom or top, one side is flat: it stays at exactly 0, or exactly 1.
   const double middle = (rise0 <= 0 || rise1 <= 0) ? 0 : (weight0 + weight1) / (weight0 / rise0 + weight1 / rise1);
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

float SongCanvasNote::GetBasicFadeLevel(double position, double clipLength) const
{
   double fadeIn, fadeOut;
   GetFades(clipLength, fadeIn, fadeOut);

   double level = 1;
   if (fadeIn > 0)
      level = std::min(level, ShapeFade(position / fadeIn, mFadeInPoint, mFadeInShape));
   if (fadeOut > 0)
      level = std::min(level, ShapeFade((clipLength - position) / fadeOut, mFadeOutPoint, mFadeOutShape));
   return static_cast<float>(level);
}

void SongCanvasNote::SaveState(FileStreamOut& out)
{
   SaveBaseState(out);
   out << mFadeIn;
   out << mFadeOut;
   out << mFadeInPoint;
   out << mFadeInShape;
   out << mFadeOutPoint;
   out << mFadeOutShape;
   out << mLoopStartBar;
   out << mMuted;
}

void SongCanvasNote::LoadState(FileStreamIn& in)
{
   LoadBaseState(in);
   if (mSongCanvas->GetLoadingRev() >= 17)
   {
      in >> mFadeIn;
      in >> mFadeOut;
      in >> mFadeInPoint;
      in >> mFadeInShape;
      in >> mFadeOutPoint;
      in >> mFadeOutShape;
   }
   if (mSongCanvas->GetLoadingRev() >= 18)
      in >> mLoopStartBar;
   if (mSongCanvas->GetLoadingRev() >= 19)
      in >> mMuted;
}

void SongCanvasNote::SaveBaseState(FileStreamOut& out)
{
   out << mRow;
   out << mCol;
   out << mLength;
   out << GetStart();
   out << GetEnd();
   out << mRackParentID;
}

void SongCanvasNote::LoadBaseState(FileStreamIn& in)
{
   in >> mRow;
   in >> mCol;
   in >> mLength;
   float val;
   in >> val;
   SetStart(val, true);
   in >> val;
   SetEnd(val);
   in >> mRackParentID;
   SetupBase(mSongCanvas->GetRackPartWithID(mRackParentID));
}
float SongCanvasNote::DragQuantizationOverride(float input, int context) { return mRackPart->GetNotePosQuantizationOverride(this, input, context); }
float SongCanvasNote::ConstrainResize(float input, bool isStartEdge) { return mRackPart->ConstrainNoteResize(this, input, isStartEdge); }
