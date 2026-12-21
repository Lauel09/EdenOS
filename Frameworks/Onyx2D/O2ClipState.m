#import <Onyx2D/O2ClipState.h>
#import <Onyx2D/O2ClipPhase.h>
#import <Onyx2D/O2ClipMask.h>
#import <Onyx2D/O2Path.h>

@implementation O2ClipState

-init {
   _type=O2ClipStateTypeNone;
   _rect=O2RectZero;
   _phases=nil;
   _integralRect=O2RectZero;
   _integralMask=nil;
   return self;
}

-(void)dealloc {
   O2PathRelease(_path);
   [_phases release];
   [_integralMask release];
   [super dealloc];
}

O2ClipStateType O2ClipStateGetType(O2ClipState *self) {
   return self->_type;
}

O2ClipState *O2ClipStateCreateCopy(O2ClipState *self) {
   O2ClipState *result=NSCopyObject(self,0,NULL);
   
   result->_path=O2PathCreateCopy(self->_path);
   result->_phases=(self->_phases!=nil)?[[NSMutableArray alloc] initWithArray:self->_phases]:nil;
   result->_integralMask=[self->_integralMask retain];
   
   return result;
}

void O2ClipStateReset(O2ClipState *self) {
   self->_type=O2ClipStateTypeNone;
   self->_rect=O2RectZero;
   O2PathRelease(self->_path);
   self->_path=nil;
   [self->_phases release];
   self->_phases=nil;
   self->_integralRect=O2RectZero;
   [self->_integralMask release];
   self->_integralMask=nil;
}

O2Path *O2ClipStateOnePath(O2ClipState *self) {
   return self->_path;
}

O2Rect O2ClipStateOneRect(O2ClipState *self) {
   return self->_rect;
}

BOOL O2ClipStateIsRectOnly(O2ClipState *self) {
   return (self->_type==O2ClipStateTypeNone || self->_type==O2ClipStateTypeOneRect);
}

O2Rect O2ClipStateIntegralRect(O2ClipState *self) {
   return self->_integralRect;
}

O2ClipMask *O2ClipStateIntegralMask(O2ClipState *self) {
   return self->_integralMask;
}

-(NSArray *)clipPhases {
   return _phases;
}

-(void)addPath:(O2Path *)path evenOdd:(BOOL)evenOdd {
   O2Rect       rect;
   BOOL         pathIsRect=O2PathIsRect(path,&rect);

   path=O2PathCreateCopy(path);

   /* Invalidate any cached integral mask when clip changes. */
   [_integralMask release];
   _integralMask=nil;

   switch(_type){
   
    case O2ClipStateTypeNone:
     if(pathIsRect){
      _type=O2ClipStateTypeOneRect;
      _rect=rect;
     }
     else {
      _type=O2ClipStateTypeOnePath;
      _evenOdd=evenOdd;
      _path=O2PathCreateCopy(path);
     }
     break;
     
    case O2ClipStateTypeOneRect:
     if(pathIsRect)
      _rect=O2RectIntersection(_rect,rect);
     else {
      _type=O2ClipStateTypeOneRectOnePath;
      _evenOdd=evenOdd;
      _path=O2PathCreateCopy(path);
     }
     break;
    
    case O2ClipStateTypeOnePath:
     if(pathIsRect){
      _type=O2ClipStateTypeOneRectOnePath;
      _rect=rect;
     }
     else {
      _type=O2ClipStateTypeManyPaths;
     }
     break;
     
    case O2ClipStateTypeOneRectOnePath:
     if(pathIsRect)
      _rect=O2RectIntersection(_rect,rect);
     else
      _type=O2ClipStateTypeOneRectManyPaths;
     break;
     
    case O2ClipStateTypeOneRectManyPaths:
     if(pathIsRect)
      _rect=O2RectIntersection(_rect,rect);
     break;

    case O2ClipStateTypeManyPaths:
    case O2ClipStateTypeManyPathsAndMasks:
     break;
   }

   O2ClipPhase *phase;
   
   if(evenOdd)
    phase=[[O2ClipPhase allocWithZone:NULL] initWithEOPath:path];
   else
    phase=O2ClipPhaseInitWithNonZeroPath([O2ClipPhase allocWithZone:NULL],path);
 
   if(_phases==nil)
    _phases=[[NSMutableArray alloc] init];
    
   [_phases addObject:phase];
   
   [phase release];
   
   O2PathRelease(path);
}

-(void)addNonZeroWindingPath:(O2Path *)path {
   [self addPath:path evenOdd:NO];
}

-(void)addEvenOddWindingPath:(O2Path *)path {
   [self addPath:path evenOdd:YES];
}

-(void)addMask:(O2Image *)image inRect:(O2Rect)rect transform:(O2AffineTransform)transform {
   O2ClipPhase *phase=[[O2ClipPhase alloc] initWithMask:image rect:rect transform:transform];
   
   [_integralMask release];
   _integralMask=nil;

   if(_phases==nil)
    _phases=[[NSMutableArray alloc] init];

   [_phases addObject:phase];

   [phase release];

   _type=O2ClipStateTypeManyPathsAndMasks;
}

@end
