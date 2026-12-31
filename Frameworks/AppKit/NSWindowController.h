/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSResponder.h>
#import <AppKit/NSStoryboard.h>

@class NSWindow, NSDocument, NSViewController;

@interface NSWindowController : NSResponder <NSSeguePerforming> {
    NSWindow *_window;
    NSString *_nibName;
    NSString *_nibPath;
    id _owner;
    NSDocument *_document;
    BOOL _shouldCloseDocument;
    BOOL _shouldCascadeWindows;
    NSString *_windowFrameAutosaveName;
    NSArray *_topLevelObjects;
}

- (id)initWithWindow:(NSWindow *)window;
- (id)initWithWindowNibName:(NSString *)nibName;
- (id)initWithWindowNibName:(NSString *)nibName owner:owner;
- (id)initWithWindowNibPath:(NSString *)nibPath owner:owner;

- (NSWindow *)window;
- (void)setWindow:(NSWindow *)window;
- (NSViewController *)contentViewController;
- (void)setContentViewController:(NSViewController *)viewController;
- (NSStoryboard *)storyboard;
- (void)_setStoryboard:(NSStoryboard *)storyboard;

- (BOOL)isWindowLoaded;
- (void)loadWindow;
- (void)windowWillLoad;
- (void)windowDidLoad;

- (void)showWindow:sender;

- (void)setDocument:(NSDocument *)document;
- (id)document;
- (void)setDocumentEdited:(BOOL)flag;

- (void)close;
- (BOOL)shouldCloseDocument;
- (void)setShouldCloseDocument:(BOOL)flag;

- (id)owner;
- (NSString *)windowNibName;
- (NSString *)windowNibPath;

- (void)setShouldCascadeWindows:(BOOL)flag;
- (BOOL)shouldCascadeWindows;

- (void)setWindowFrameAutosaveName:(NSString *)name;
- (NSString *)windowFrameAutosaveName;

- (void)synchronizeWindowTitleWithDocumentName;
- (NSString *)windowTitleForDocumentDisplayName:(NSString *)displayName;

- (IBAction)dismissController:(id)sender;
- (BOOL)shouldPerformSegueWithIdentifier:(NSStoryboardSegueIdentifier)identifier sender:(id)sender;
- (void)prepareForSegue:(NSStoryboardSegue *)segue sender:(id)sender;
- (void)performSegueWithIdentifier:(NSStoryboardSegueIdentifier)identifier sender:(id)sender;

- (NSArray *)_storyboardSegueTemplates;
- (void)_setStoryboardSegueTemplates:(NSArray *)templates;
- (void)_addStoryboardSegueTemplate:(id)segueTemplate;

@end
