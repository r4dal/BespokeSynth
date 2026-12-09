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
   bool mMuted{ false }; //A muted clip stays on the canvas without playing.
   int mLoopStartBar{ 0 }; //The bar that loopers start on in this enabler clip, counted from 1. 0 leaves them alone.

   //Fades at both ends of the clip, for clips that fade a sound or a value. Their length is in seconds for sampler
   //clips, whose audio has a fixed length, and in measures for the others.
   double mFadeIn{ 0 };
   double mFadeOut{ 0 };
   //The curve of each fade passes through one point: how far from the silent end it is, and the level there.
   //Both run from 0 to 1, and equal values give a straight line. A level of 0 keeps everything before the point silent.
   double mFadeInPoint{ .5 };
   double mFadeInShape{ .5 };
   double mFadeOutPoint{ .5 };
   double mFadeOutShape{ .5 };
   static constexpr double kMinFadePoint = .02;
   static constexpr double kMaxFadePoint = .98;
   static constexpr float kMinWidthForShape = 16; //Narrower fades have no handle to bend them.
   static constexpr float kMinWidthForFades = 24; //Narrower clips have no fade handles.
   static constexpr float kFadeHandleSize = 6;
   //The level of a fade curve, from 0 to 1, for how far through the fade it is.
   static double ShapeFade(double progress, double point, double shape);
   //The fades as applied: they can't overlap, or be longer than a clip that has since been shortened.
   void GetFades(double clipLength, double& fadeIn, double& fadeOut) const;
   //From 0 to 1, for a position from the start of the clip, in the same units as the fades.
   float GetBasicFadeLevel(double position, double clipLength) const;

protected:
   void SaveBaseState(FileStreamOut& out); //Everything but the fades, which clips of a kind with extra data save themselves.
   void LoadBaseState(FileStreamIn& in);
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
   float mPlayGlow{ 0.0f }; //How lit the clip is, between 0 and 1.
   double mGlobalTimeActivated{ 0 };
   ofRectangle mBufferedRect;
};
