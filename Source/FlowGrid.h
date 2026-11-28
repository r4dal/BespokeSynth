#pragma once
#include "IDrawableModule.h"
#include "FlowGridElement.h"
#include "ModuleContainer.h"

//Docs in FlowGrid.cpp -Ark

struct FlowNameAssigment
{
   std::string internalName;
   std::string displayName;
   int index;
};

class IFlowGridListener
{
public:
   virtual ~IFlowGridListener() = default;

   virtual void onFlowGridNewSelection(FlowGridElement* element) {} //Always returns a valid element.
   virtual void OnElementLoaded(FlowGridElement* element) {} //Returns a freshly pre-initialized element from the factory. Will be initialized after this call.
   virtual void onFlowGridSelectionCleared(FlowGridElement* element){}; //Refers to the old selected element before selection being cleared.
   virtual void onFlowGridResize(float newBoundsX, float newBoundsY, float oldBoundsX, float oldBoundsY){}; //The grid is resizing in some direction, ignore, and it may clip.
};

class FlowGridElementFactory
{
public:
   virtual ~FlowGridElementFactory() = default;
   virtual FlowGridElement* Create(std::string typeName) = 0;
};

class FlowGrid
{
public:
   FlowGrid(int x, int y, int w, int h, int startNumRows, IDrawableModule* owner, IFlowGridListener* listener);
   ~FlowGrid();
   void CreateUIControls();
   void MouseReleased();
   bool MouseMoved(float x, float y);
   void OnClicked(float x, float y, bool right);

   bool MouseScrolled(float x, float y, float scrollX, float scrollY, bool isSmoothScroll, bool isInvertedScroll);
   int GetRowCount() const { return static_cast<int>(mRows.size()); }

   void SetDimensions(float width, float mRowHeight = -1);
   float GetWidth() const { return mWidth; }
   float GetHeight() const { return mHeight; }
   float GetMinWidth() const;
   void SetBackgroundColour(float r, float g, float b, float a) { mBackgroundColor.set(r, g, b, a); }
   void DrawModule();

   void SetMaxRows(int rowNum) { mMaxRows = rowNum; }
   void SetMinRows(int rowNum) { mMinRows = rowNum; }

   float GetRowHeight() { return mRowYSize; }
   void AddFlowElement(FlowGridElement* newElement, bool preSetup = false);
   void AddToRow(FlowGridElement* element, int row);
   void RowNotifyPostResize(int row) const;
   void InsertToRow(FlowGridElement* element, int row, int index);
   void MoveToRow(FlowGridElement* element, int row, int index);
   void CheckCleanupRows();
   void UpdateRow(int index, bool updateFillState);
   int GetRowIndexOfElement(FlowGridElement* element) const;
   void RecalculateFlowGrid();
   void ReturnName(FlowNameAssigment* nAssign);
   void AddRow();
   void PopRow();
   void ResizeFlowGrid();
   void InitAllFlowElements() const; //Only called automatically after the parent module is initialized.
   std::vector<FlowGridElement*> GetAllElements() { return mElementList; }

   //Removes and deletes the Flow Element. If the element is multithreaded (also on the audio thread) call
   //ScheduleDeletion() first, then Delete or Cleanup in the audio thread.
   void DeleteFlowElement(FlowGridElement* element);
   void ScheduleDeletion(FlowGridElement* element); //Schedules a rack module for deletion. Removes it from call chains and readies it for Cleanup.
   int DisposeScheduled(); //Deletes all modules in queue for cleanup. Returns the number of cleanings, if any.

   void SetAllowDragAndDrop(bool setAllow) { mAllowDragAndDrop = setAllow; }
   void SetSelectedGridElement(FlowGridElement* element);
   FlowNameAssigment* GetInternalNameForFlowElement(std::string name);


   virtual void SaveElements(FileStreamOut& out);
   virtual void LoadElements(FlowGridElementFactory* factory, FileStreamIn& in);
   //Which row each element sits in, and in what order. Load after LoadElements().
   void SaveRowLayout(FileStreamOut& out) const;
   void LoadRowLayout(FileStreamIn& in);

   FlowGridElement* GetSelectedGridElement() const { return mSelectedElement; }
   FlowGridElement* GetHoveredGridElement() const { return mHoveredElement; }
   FlowGridElement* GetDraggedGridElement() const { return mDraggedElement; }

   struct FlowGridRow
   {
      bool isOverfilled; //No more elements allowed to be placed inside. Already inside may still move freely.
      bool isFilled; //Currently packed, free elements cannot be moved there automatically.
      std::vector<FlowGridElement*> elements;
   };
   std::vector<FlowGridRow> mRows;

   void SetPosition(int x, int y)
   {
      mX = x;
      mY = y;
   };
   ofVec2f GetPosition() const { return ofVec2f{ mX, mY }; };

protected:
   int TryGetSlot(int targetRow);
   bool IsRowOverfilled(int row);

   struct FlowNameRecord
   {
      std::string name;
      int index;
      std::vector<int> freeIndexes{};
   };

   std::vector<FlowNameRecord> mFlowNameRecords;

private:
   void DeregisterElement(FlowGridElement*);

   enum FlowGridDirection
   {
      Left,
      Right,
      Center
   };

   FlowGridDirection mSortDirection{ Left };


   FlowGridElement* mSelectedElement{ nullptr };
   FlowGridElement* mHoveredElement{ nullptr };
   FlowGridElement* mDraggedElement{ nullptr };

   FlowGridElement* mLastHoveredElement{ nullptr };
   FlowGridElement* mLastSelectedElement{ nullptr };
   IFlowGridListener* mListener;
   std::vector<FlowGridElement*> mElementList;
   std::vector<FlowGridElement*> mDisposalQueue;
   float mRowScalingSize[30];


   bool mAllowDragAndDrop = { true }; //If it allows elements to be dragged around the gridspace by the user.
   float mRowYSize = {};

   float const mDragDistance{ 12 }; //How far to drag in px before it considers a movement a "dragging" operation.

   float mElementXSpacing = { 4 }; //The amount of space between each element.
   float mElementYSpacing = { 2 };
   float mRowXBorderOffset = 2;
   float mRowYBorderOffset = 2;
   ofColor mBackgroundColor = { 0, 0, 0, 75 };

   int mElementNameIndex = 0;
   int mSnapDragIndex;
   int mSnapDragRow;
   ofRectangle mRackPartDragGhostRect;
   bool mHovered{ false };
   bool mDragging{ false }; //Is an element currently being dragged?
   ofVec2f mStartDragMouse;
   bool mPressed{ false };
   int mDragElementRow;
   ofVec2f mStartDragElementPos;
   IDrawableModule* mOwner;
   bool mSkipGridRecalculation{ false };

   ofVec2f mDragSnapIndicatorPos{ -5, 0 };
   int mMaxRows = 201;
   int mMinRows = 2; //Number of rows to always display.
   int mDebugIter = 0;
   int mRowCountOnDragStart = -1;
   bool mSuggestedRowActive = false;
   float mMinOverfilledSize{ 0 };

   float mWidth = 0;
   float mHeight = 0;
   float mX = 0;
   float mY = 0;
};
