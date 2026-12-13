#import <Foundation/Foundation.h>

int main(void) {
    @autoreleasepool {
        NSMutableArray *log = [NSMutableArray array];
        NSBlockOperation *op = [NSBlockOperation blockOperationWithBlock:^{
            [log addObject:@"a"];
        }];
        [op addExecutionBlock:^{ [log addObject:@"b"]; }];
        [op addExecutionBlock:^{ [log addObject:@"c"]; }];
        printf("count %lu ready %d exec %d fin %d\n",
            (unsigned long)[[op executionBlocks] count], [op isReady],
            [op isExecuting], [op isFinished]);
        [op start];
        printf("after %s exec %d fin %d\n",
            [[log componentsJoinedByString:@","] UTF8String],
            [op isExecuting], [op isFinished]);
        NSBlockOperation *empty = [[NSBlockOperation alloc] init];
        printf("empty %lu\n", (unsigned long)[[empty executionBlocks] count]);
        [empty start];
        printf("emptyAfter fin %d\n", [empty isFinished]);
        NSBlockOperation *c = [NSBlockOperation blockOperationWithBlock:^{ [log addObject:@"never"]; }];
        [c cancel];
        [c start];
        printf("cancelled %s cancelled %d\n", [[log componentsJoinedByString:@","] UTF8String], [c isCancelled]);
        @try {
            [op addExecutionBlock:^{ [log addObject:@"late"]; }];
            printf("late added\n");
        } @catch (NSException *e) {
            printf("late throw %s\n", [[e name] UTF8String]);
        }
        [op start];
        printf("restart %s\n", [[log componentsJoinedByString:@","] UTF8String]);
    }
    return 0;
}
