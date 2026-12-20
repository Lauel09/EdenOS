/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * usernoted_proto.h -- Shared service names & constants for EdenOS usernoted.
 */

#ifndef EDEN_USERNOTED_PROTO_H
#define EDEN_USERNOTED_PROTO_H

#define USERNOTED_XPC_SERVICE       "com.apple.usernoted.client"
#define USERNOTED_UNC_SERVICE       "com.apple.UNCUserNotification"
#define USERNOTED_DND_NOTIFY_KEY    "com.edenos.focus.dnd"
#define USERNOTED_DEFAULT_DB_DIR    "/var/db/usernoted"
#define USERNOTED_DEFAULT_DB_PATH   "/var/db/usernoted/notifications.db"

/* Trigger types matching UserNotifications.framework */
#define UN_TRIGGER_IMMEDIATE        0
#define UN_TRIGGER_TIME_INTERVAL    1
#define UN_TRIGGER_CALENDAR         2

/* Authorization status matching UNAuthorizationStatus */
#define UN_AUTH_NOT_DETERMINED      0
#define UN_AUTH_DENIED              1
#define UN_AUTH_AUTHORIZED          2

#endif /* EDEN_USERNOTED_PROTO_H */
