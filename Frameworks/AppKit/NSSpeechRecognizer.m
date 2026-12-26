/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSSpeechRecognizer implementation. */
#import "NSSpeechRecognizer.h"

@implementation NSSpeechRecognizer {
    id<NSSpeechRecognizerDelegate> _delegate;
    NSArray *_commands;
    NSString *_displayedCommandsTitle;
    BOOL _listensInForegroundOnly;
    BOOL _blocksOtherRecognizers;
    BOOL _listening;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _delegate = nil;
        _commands = nil;
        _displayedCommandsTitle = nil;
        _listensInForegroundOnly = NO;
        _blocksOtherRecognizers = NO;
        _listening = NO;
    }
    return self;
}

- (void)dealloc {
    [_commands release];
    [_displayedCommandsTitle release];
    [super dealloc];
}

- (id<NSSpeechRecognizerDelegate>)delegate {
    return _delegate;
}

- (void)setDelegate:(id<NSSpeechRecognizerDelegate>)delegate {
    _delegate = delegate;
}

- (NSArray *)commands {
    return _commands;
}

- (void)setCommands:(NSArray *)commands {
    NSArray *copy = [commands copy];
    [_commands release];
    _commands = copy;
}

- (NSString *)displayedCommandsTitle {
    return _displayedCommandsTitle;
}

- (void)setDisplayedCommandsTitle:(NSString *)title {
    NSString *copy = [title copy];
    [_displayedCommandsTitle release];
    _displayedCommandsTitle = copy;
}

- (BOOL)listensInForegroundOnly {
    return _listensInForegroundOnly;
}

- (void)setListensInForegroundOnly:(BOOL)flag {
    _listensInForegroundOnly = flag;
}

- (BOOL)blocksOtherRecognizers {
    return _blocksOtherRecognizers;
}

- (void)setBlocksOtherRecognizers:(BOOL)flag {
    _blocksOtherRecognizers = flag;
}

- (BOOL)isListening {
    return _listening;
}

- (void)startListening {
    _listening = YES;
}

- (void)stopListening {
    _listening = NO;
}

- (void)_processRecognitionResult:(NSString *)command {
    if (!_listening || command == nil)
        return;
    if (_commands != nil && ![_commands containsObject:command])
        return;
    if ([_delegate respondsToSelector:
                        @selector(speechRecognizer:didRecognizeCommand:)]) {
        [_delegate speechRecognizer:self didRecognizeCommand:command];
    }
}

@end
