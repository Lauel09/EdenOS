#import <AppKit/NSDockTile.h>
#import <Foundation/NSBundle.h>
#import <Foundation/NSProcessInfo.h>
#import <Foundation/NSString.h>
#include <string.h>
#include <unistd.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include "../../CoreServices/Dock/DockIPC.h"

static void eden_dock_send_badge(NSString *badgeLabel) {
   mach_port_t srv = MACH_PORT_NULL;
   if (bootstrap_look_up(bootstrap_port, EDEN_DOCK_SERVICE_NAME, &srv) != KERN_SUCCESS ||
       srv == MACH_PORT_NULL) {
      return;
   }
   mach_port_t reply = MACH_PORT_NULL;
   if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS) {
      mach_port_deallocate(mach_task_self(), srv);
      return;
   }

   dock_msg_set_badge_req_t req;
   memset(&req, 0, sizeof(req));
   req.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND,
                                         MACH_MSG_TYPE_MAKE_SEND_ONCE);
   req.header.msgh_size = sizeof(req);
   req.header.msgh_remote_port = srv;
   req.header.msgh_local_port = reply;
   req.header.msgh_id = DOCK_MSG_SET_BADGE;
   req.pid = (int32_t)getpid();

   NSString *bid = [[NSBundle mainBundle] bundleIdentifier];
   NSString *aname = [[NSProcessInfo processInfo] processName];
   if (bid != nil) {
      const char *s = [bid UTF8String];
      if (s) strncpy(req.bundle_id, s, DOCK_NAME_MAX - 1);
   }
   if (aname != nil) {
      const char *s = [aname UTF8String];
      if (s) strncpy(req.app_name, s, DOCK_NAME_MAX - 1);
   }
   if (badgeLabel != nil) {
      const char *s = [badgeLabel UTF8String];
      if (s) strncpy(req.badge, s, DOCK_BADGE_MAX - 1);
   }

   kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                               sizeof(req), 0, MACH_PORT_NULL, 500, MACH_PORT_NULL);
   if (kr == KERN_SUCCESS) {
      union {
         dock_msg_set_badge_rep_t rep;
         unsigned char raw[128];
      } rbuf;
      memset(&rbuf, 0, sizeof(rbuf));
      (void)mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                     0, sizeof(rbuf), reply, 500, MACH_PORT_NULL);
   }
   mach_port_destroy(mach_task_self(), reply);
   mach_port_deallocate(mach_task_self(), srv);
}

@implementation NSDockTile

-(id)initWithOwner:owner {
   _owner=owner;
   _size=NSMakeSize(48, 48);
   _showsApplicationBadge=YES;
   return self;
}

-(void)dealloc {
   [_badgeLabel release];
   [_contentView release];
   [super dealloc];
}

-(NSSize)size {
   return _size;
}

-(id)owner {
   return _owner;
}

-(NSString *)badgeLabel {
   return _badgeLabel;
}

-(NSView *)contentView {
   return _contentView;
}

-(BOOL)showsApplicationBadge {
   return _showsApplicationBadge;
}

-(void)setBadgeLabel:(NSString *)value {
   value=[value copy];
   [_badgeLabel release];
   _badgeLabel=value;
   eden_dock_send_badge(_badgeLabel);
}

-(void)setContentView:(NSView *)view {
   view=[view retain];
   [_contentView release];
   _contentView=view;
}

-(void)setShowsApplicationBadge:(BOOL)value {
   _showsApplicationBadge=value;
}

-(void)display {
   eden_dock_send_badge(_badgeLabel);
}

@end
