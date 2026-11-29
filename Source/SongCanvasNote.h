#pragma once
#include "CanvasElement.h"

class SongCanvas;
class SongCanvasRackElement;
class SongCanvasNote : public CanvasElement
{
public:
   SongCanvasNote(Canvas* canvas, int col, int row, float offset, float length);
   explicit SongCanvasNote(Canvas* canvas); //Simplified constructor, uses default values and skips the setup based on selected call. For loading.
   void SetupBase(SongCanvasRackElement* templateElement);
   static CanvasElement* Create(Canvas* canvas, int col, int row, int args);

   CanvasElement* CreateDuplicate() const override;

   SongCanvasRackElement* GetRackElement() const { return mRackPart; }
   void SaveState(FileStreamOut& out) override;
   void LoadState(FileStreamIn& in) override;
   bool IsResizable() const override { return mAllowResizing; };
   void SetAllowResize(bool allow) { mAllowResizing = allow; }
   uint32_t GetIndex() const { return mIndex; }
   Canvas* GetCanvas() const { return mCanvas; }
   float DragQuantizationOverride(float input, int context) override;
   float ConstrainResize(float input, bool isStartEdge) override;
   SongCanvas* GetSongCanvas() const { return mSongCanvas; }

   int GetRackParentId() const { return mRackParentID; }
   void LateDraw() const;

   //Added offsets to the current ones.
   float mTextDrawXOffset = 2;
   float mTextDrawYOffset = 0;

   //The part of the clip currently drawn, from 0 to 1. Less than all of it when scrolled partly out of view.
   float mVisibleStart{ 0 };
   float mVisibleEnd{ 1 };

   ofColor mCurrentColor;
   ofColor mCurrentColorGrad;
   bool mDarkText{ false }; //For clips too light to carry white text.

protected:
   bool CanDragSnapToZero() override { return false; };
   NoteInterval GetMinLengthIntervals() override { return kInterval_64n; };

private:
   void DrawContents(bool clamp, bool wrapped, ofVec2f offset) override;

   std::string mDisplayName;
   std::string* mName;
   std::string mNameCache;
   float mCachedNameSize;
   SongCanvas* mSongCanvas;
   SongCanvasRackElement* mRackPart{ nullptr };
   int mIndex{ 0 };
   int mRackParentID;
   bool mAllowResizing{ true };

   float mRenderActivateHighlight{ 0.0f };
   double mGlobalTimeActivated{ 0 };
   ofRectangle mBufferedRect;
};
