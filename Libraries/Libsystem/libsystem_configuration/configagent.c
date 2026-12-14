/* SPDX-License-Identifier: MPL-2.0
 * libsystem_configuration config-agent accessors. Semantics follow Apple:
 * BSD/usr.sbin/configd/config-agent-info/config_agent_info.c (agent
 * domain/type checks, plist payload parsing, NameServers/SearchDomains
 * dictionary keys) and libSystemConfiguration_client.c fork handlers.
 * The netagent layout is SDK: Kernel/xnu/bsd/net/network_agent.h.
 * _nwi_config_agent_copy_data (daemon-owned) lives in dnsinfo.c.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <uuid/uuid.h>
#include <xpc/private.h>
#include <xpc/xpc.h>

struct c83_netagent {
	uuid_t uuid;
	char domain[32];
	char type[32];
	char desc[128];
	uint32_t flags;
	uint32_t data_size;
	uint8_t data[0];
};
_Static_assert(offsetof(struct c83_netagent, domain) == 16, "netagent.domain");
_Static_assert(offsetof(struct c83_netagent, type) == 48, "netagent.type");
_Static_assert(offsetof(struct c83_netagent, desc) == 80, "netagent.desc");
_Static_assert(offsetof(struct c83_netagent, flags) == 208, "netagent.flags");
_Static_assert(offsetof(struct c83_netagent, data_size) == 212, "netagent.data_size");
_Static_assert(offsetof(struct c83_netagent, data) == 216, "netagent.data");
_Static_assert(sizeof(struct c83_netagent) == 216, "netagent head");

extern bool _dispatch_is_fork_of_multithreaded_parent(void);
extern const void *_nwi_config_agent_copy_data(const struct c83_netagent *, uint64_t *);

static bool
c83_is_a_config_agent(const struct c83_netagent *a)
{
	if (a == NULL)
		return false;
	if (a->domain[0] == '\0' || strcmp(a->domain, "SystemConfig") != 0)
		return false;
	return true;
}

bool
is_config_agent_type_dns(const struct c83_netagent *a)
{
	if (!c83_is_a_config_agent(a))
		return false;
	if (a->type[0] == '\0' || strcmp(a->type, "DNSAgent") != 0)
		return false;
	return true;
}

bool
is_config_agent_type_proxy(const struct c83_netagent *a)
{
	if (!c83_is_a_config_agent(a))
		return false;
	if (a->type[0] == '\0' || strcmp(a->type, "ProxyAgent") != 0)
		return false;
	return true;
}

xpc_object_t
config_agent_copy_dns_information(const struct c83_netagent *a)
{
	if (!is_config_agent_type_dns(a))
		return NULL;
	if ((int32_t)a->data_size <= 0) {
		if (strncmp(a->desc, "DNSAgent(p)", sizeof("DNSAgent(p)") - 1) != 0 &&
		    strncmp(a->desc, "DNSAgent(m)", sizeof("DNSAgent(m)") - 1) != 0) {
			const char *d = a->desc[0] != '\0' ? a->desc : "DNSAgent";
			syslog(LOG_ERR, "Cannot parse config agent (%s). No data available", d);
		}
		return NULL;
	}
	return xpc_create_from_plist(a->data, a->data_size);
}

xpc_object_t
config_agent_copy_proxy_information(const struct c83_netagent *a)
{
	if (!is_config_agent_type_proxy(a))
		return NULL;
	if ((int32_t)a->data_size <= 0) {
		const char *d = a->desc[0] != '\0' ? a->desc : "ProxyAgent";
		syslog(LOG_ERR, "Cannot parse config agent (%s). No data available", d);
		return NULL;
	}
	return xpc_create_from_plist(a->data, a->data_size);
}

xpc_object_t
config_agent_get_dns_nameservers(xpc_object_t o)
{
	if (o == NULL || xpc_get_type(o) != XPC_TYPE_DICTIONARY)
		return NULL;
	return xpc_dictionary_get_value(o, "NameServers");
}

xpc_object_t
config_agent_get_dns_searchdomains(xpc_object_t o)
{
	if (o == NULL || xpc_get_type(o) != XPC_TYPE_DICTIONARY)
		return NULL;
	return xpc_dictionary_get_value(o, "SearchDomains");
}

void
config_agent_free_dns_information(xpc_object_t o)
{
	if (o == NULL) {
		syslog(LOG_ERR, "Attempting to free invalid resolver");
		return;
	}
	xpc_release(o);
}

void
config_agent_free_proxy_information(xpc_object_t o)
{
	if (o == NULL) {
		syslog(LOG_ERR, "Attempting to free proxy configuration");
		return;
	}
	xpc_release(o);
}

static void
c83_agent_uuid(xpc_object_t info, uuid_t uuid)
{
	__block xpc_object_t found = NULL;
	if (xpc_get_type(info) == XPC_TYPE_ARRAY) {
		xpc_array_apply(info, ^bool(size_t i, xpc_object_t v) {
			(void)i;
			if (v != NULL && xpc_get_type(v) == XPC_TYPE_DICTIONARY) {
				found = xpc_dictionary_get_value(v, "OutOfBandDataUUID");
				if (found != NULL)
					return false;
			}
			return true;
		});
	} else if (xpc_get_type(info) == XPC_TYPE_DICTIONARY) {
		found = xpc_dictionary_get_value(info, "OutOfBandDataUUID");
	}
	if (found != NULL && xpc_get_type(found) == XPC_TYPE_DATA &&
	    xpc_data_get_length(found) >= sizeof(uuid_t)) {
		uuid_copy(uuid, xpc_data_get_bytes_ptr(found));
	} else {
		uuid_clear(uuid);
	}
}

xpc_object_t
config_agent_update_proxy_information(xpc_object_t o)
{
	struct c83_netagent agent;
	uint64_t len = 0;
	const void *buf;
	xpc_object_t r = NULL;

	if (o == NULL)
		return NULL;
	c83_agent_uuid(o, agent.uuid);
	if (!uuid_is_null(agent.uuid)) {
		memset(agent.type, 0, sizeof(agent.type));
		strlcpy(agent.type, "ProxyAgent", sizeof(agent.type));
		buf = _nwi_config_agent_copy_data(&agent, &len);
		if (buf != NULL && len > 0) {
			r = xpc_create_from_plist((uint8_t *)(uintptr_t)buf, (size_t)len);
			free((void *)buf);
		}
	}
	return r;
}

static bool c83_sc_available = true;

void _libSC_info_fork_prepare(void) { }

void _libSC_info_fork_parent(void) { }

void _libSC_info_fork_child(void)
{
	if (_dispatch_is_fork_of_multithreaded_parent())
		c83_sc_available = false;
}
