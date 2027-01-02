/*
 * ravynOS: DriverKit kernel entry points are unsupported on this kernel.
 * The OSS iig tool generates headers only (no .iig.cpp implementations),
 * so this file provides the out-of-line definitions the kernel links
 * against.  Every entry logs and fails; none pretends to work.
 *
 * The metaClass placeholders point at OSObject's metaclass because the
 * DriverKit classes are never instantiated here; they exist only so the
 * unsupported paths can be linked.
 */
#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <IOKit/IOUserServer.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOExtensiblePaniclog.h>
#include <IOKit/IODMACommand.h>
#include <DriverKit/IOEventLink.h>
#include <DriverKit/IOWorkGroup.h>
#include <DriverKit/IODispatchSource.h>
#include <DriverKit/IODataQueueDispatchSource.h>
#include <DriverKit/IOInterruptDispatchSource.h>
#include <DriverKit/IOServiceNotificationDispatchSource.h>
#include <DriverKit/IOServiceStateNotificationDispatchSource.h>
#include <DriverKit/OSAction.h>

static kern_return_t
ravyn_driverkit_unsupported(const char * what)
{
	IOLog("ravynOS: DriverKit %s is not supported by this kernel\n", what);
	return kIOReturnUnsupported;
}

/* ---- OSObject ---- */

kern_return_t
OSObject::Dispatch(const IORPC rpc)
{
	return ravyn_driverkit_unsupported("OSObject::Dispatch");
}

kern_return_t
OSObject::MetaClass::Dispatch(const IORPC rpc)
{
	ravyn_driverkit_unsupported("OSObject::MetaClass::Dispatch");
	return OSMetaClassBase::Dispatch(rpc);
}

kern_return_t
OSObject::CopyDispatchQueue(const char * name, IODispatchQueue ** queue,
    OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("OSObject::CopyDispatchQueue");
}

/* ---- OSAction ---- */

const OSMetaClass * const OSAction::metaClass = &OSObject::gMetaClass;

void
OSAction::Aborted(OSDispatchMethod supermethod)
{
	ravyn_driverkit_unsupported("OSAction::Aborted");
}

/* ---- IOService ---- */

kern_return_t
IOService::Dispatch(const IORPC rpc)
{
	return ravyn_driverkit_unsupported("IOService::Dispatch");
}

kern_return_t
IOService::MetaClass::Dispatch(const IORPC rpc)
{
	ravyn_driverkit_unsupported("IOService::MetaClass::Dispatch");
	return OSMetaClassBase::Dispatch(rpc);
}

kern_return_t
IOService::Start(IOService * provider, OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IOService::Start");
}

kern_return_t
IOService::Stop(IOService * provider, OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IOService::Stop");
}

void
IOService::Stop_async(IOService * provider, OSDispatchMethod supermethod)
{
	ravyn_driverkit_unsupported("IOService::Stop_async");
}

kern_return_t
IOService::ClientCrashed(IOService * client, uint64_t options,
    OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IOService::ClientCrashed");
}

kern_return_t
IOService::SetPowerState(uint32_t powerFlags, OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IOService::SetPowerState");
}

kern_return_t
IOService::UserSetProperties(OSObject * properties,
    OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IOService::UserSetProperties");
}

kern_return_t
IOService::StateNotificationItemCreate(OSString * itemName,
    OSDictionary * value, OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IOService::StateNotificationItemCreate");
}

kern_return_t
IOService::StateNotificationItemSet(OSString * itemName,
    OSDictionary * value, OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IOService::StateNotificationItemSet");
}

kern_return_t
IOService::_NewUserClient(uint32_t type, OSDictionary * entitlements,
    IOUserClient ** userClient, OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IOService::_NewUserClient");
}

IOReturn
IOService::UpdateReport(OSData * channels, uint32_t action,
    uint32_t * outElementCount, uint64_t offset, uint64_t capacity,
    IOMemoryDescriptor * buffer, OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IOService::UpdateReport");
}

IOReturn
IOService::ConfigureReport(OSData * channels, uint32_t action,
    uint32_t * outCount, OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IOService::ConfigureReport");
}

/* ---- IOUserServer ---- */

kern_return_t
IOUserServer::Dispatch(const IORPC rpc)
{
	return ravyn_driverkit_unsupported("IOUserServer::Dispatch");
}

kern_return_t
IOUserServer::MetaClass::Dispatch(const IORPC rpc)
{
	ravyn_driverkit_unsupported("IOUserServer::MetaClass::Dispatch");
	return OSMetaClassBase::Dispatch(rpc);
}

kern_return_t
IOUserServer::LoadModule(const char * path, OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IOUserServer::LoadModule");
}

kern_return_t
IOUserServer::Exit(const char * reason, OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IOUserServer::Exit");
}

/* ---- IOUserClient ---- */

kern_return_t
IOUserClient::Dispatch(const IORPC rpc)
{
	return ravyn_driverkit_unsupported("IOUserClient::Dispatch");
}

kern_return_t
IOUserClient::MetaClass::Dispatch(const IORPC rpc)
{
	ravyn_driverkit_unsupported("IOUserClient::MetaClass::Dispatch");
	return OSMetaClassBase::Dispatch(rpc);
}

kern_return_t
IOUserClient::CreateActionKernelCompletion(size_t referenceSize,
    OSAction ** action)
{
	return ravyn_driverkit_unsupported("IOUserClient::CreateActionKernelCompletion");
}

kern_return_t
IOUserClient::CopyClientMemoryForType(uint64_t type, uint64_t * options,
    IOMemoryDescriptor ** memory, OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IOUserClient::CopyClientMemoryForType");
}

kern_return_t
IOUserClient::_ExternalMethod(uint64_t selector,
    const unsigned long long * scalarInput, uint32_t scalarInputCount,
    OSData * structureInput, IOMemoryDescriptor * structureInputDescriptor,
    unsigned long long * scalarOutput, uint32_t * scalarOutputCount,
    uint64_t structureOutputMaximumSize, OSData ** structureOutput,
    IOMemoryDescriptor * structureOutputDescriptor, OSAction * completion,
    OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IOUserClient::_ExternalMethod");
}

/* ---- IOMemoryDescriptor / IOMemoryMap / IOBufferMemoryDescriptor ---- */

kern_return_t
IOMemoryDescriptor::Dispatch(const IORPC rpc)
{
	return ravyn_driverkit_unsupported("IOMemoryDescriptor::Dispatch");
}

kern_return_t
IOMemoryDescriptor::MetaClass::Dispatch(const IORPC rpc)
{
	ravyn_driverkit_unsupported("IOMemoryDescriptor::MetaClass::Dispatch");
	return OSMetaClassBase::Dispatch(rpc);
}

kern_return_t
IOMemoryMap::Dispatch(const IORPC rpc)
{
	return ravyn_driverkit_unsupported("IOMemoryMap::Dispatch");
}

kern_return_t
IOMemoryMap::MetaClass::Dispatch(const IORPC rpc)
{
	ravyn_driverkit_unsupported("IOMemoryMap::MetaClass::Dispatch");
	return OSMetaClassBase::Dispatch(rpc);
}

kern_return_t
IOBufferMemoryDescriptor::Dispatch(const IORPC rpc)
{
	return ravyn_driverkit_unsupported("IOBufferMemoryDescriptor::Dispatch");
}

kern_return_t
IOBufferMemoryDescriptor::MetaClass::Dispatch(const IORPC rpc)
{
	ravyn_driverkit_unsupported("IOBufferMemoryDescriptor::MetaClass::Dispatch");
	return OSMetaClassBase::Dispatch(rpc);
}

/* ---- IOExtensiblePaniclog ---- */

kern_return_t
IOExtensiblePaniclog::Dispatch(const IORPC rpc)
{
	return ravyn_driverkit_unsupported("IOExtensiblePaniclog::Dispatch");
}

kern_return_t
IOExtensiblePaniclog::MetaClass::Dispatch(const IORPC rpc)
{
	ravyn_driverkit_unsupported("IOExtensiblePaniclog::MetaClass::Dispatch");
	return OSMetaClassBase::Dispatch(rpc);
}

/* ---- IODMACommand ---- */

kern_return_t
IODMACommand::Dispatch(const IORPC rpc)
{
	return ravyn_driverkit_unsupported("IODMACommand::Dispatch");
}

kern_return_t
IODMACommand::MetaClass::Dispatch(const IORPC rpc)
{
	ravyn_driverkit_unsupported("IODMACommand::MetaClass::Dispatch");
	return OSMetaClassBase::Dispatch(rpc);
}

kern_return_t
IODMACommand::CompleteDMA(uint64_t options, OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IODMACommand::CompleteDMA");
}

/* ---- DriverKit dispatch sources and links ---- */

const OSMetaClass * const IODispatchQueue::metaClass = &OSObject::gMetaClass;
const OSMetaClass * const IOEventLink::metaClass = &OSObject::gMetaClass;
const OSMetaClass * const IOWorkGroup::metaClass = &OSObject::gMetaClass;
const OSMetaClass * const IODataQueueDispatchSource::metaClass = &OSObject::gMetaClass;
const OSMetaClass * const IOInterruptDispatchSource::metaClass = &OSObject::gMetaClass;
const OSMetaClass * const IOServiceNotificationDispatchSource::metaClass = &OSObject::gMetaClass;
const OSMetaClass * const IOServiceStateNotificationDispatchSource::metaClass = &OSObject::gMetaClass;

const OSMetaClass * const IODispatchSource::metaClass = &OSObject::gMetaClass;

const OSMetaClass *
IODispatchSource::getMetaClass() const
{
	return metaClass;
}

void
IODispatchSource::operator delete(void * mem, size_t size)
{
	OSObject::operator delete(mem, size);
}

kern_return_t
IODispatchSource::Dispatch(const IORPC rpc)
{
	return ravyn_driverkit_unsupported("IODispatchSource::Dispatch");
}

IODispatchSource::~IODispatchSource()
{
}

kern_return_t
IODispatchSource::MetaClass::Dispatch(const IORPC rpc)
{
	ravyn_driverkit_unsupported("IODispatchSource::MetaClass::Dispatch");
	return OSMetaClassBase::Dispatch(rpc);
}

kern_return_t
IODispatchSource::Cancel(IODispatchSourceCancelHandler handler,
    OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IODispatchSource::Cancel");
}

kern_return_t
IODispatchSource::SetEnableWithCompletion(bool enable,
    IODispatchSourceCancelHandler handler, OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IODispatchSource::SetEnableWithCompletion");
}

kern_return_t
IODispatchSource::CheckForWork(bool synchronous, OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IODispatchSource::CheckForWork");
}

kern_return_t
IODispatchSource::SetEnable(bool enable, OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IODispatchSource::SetEnable");
}

kern_return_t
IOEventLink::SetEventlinkPort(mach_port_t port, OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IOEventLink::SetEventlinkPort");
}

kern_return_t
IOWorkGroup::SetWorkGroupPort(mach_port_t port, OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IOWorkGroup::SetWorkGroupPort");
}

void
IODataQueueDispatchSource::DataAvailable(OSAction * action,
    OSDispatchMethod supermethod)
{
	ravyn_driverkit_unsupported("IODataQueueDispatchSource::DataAvailable");
}

void
IODataQueueDispatchSource::DataServiced(OSAction * action,
    OSDispatchMethod supermethod)
{
	ravyn_driverkit_unsupported("IODataQueueDispatchSource::DataServiced");
}

kern_return_t
IODataQueueDispatchSource::CopyDataAvailableHandler(OSAction ** action,
    OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IODataQueueDispatchSource::CopyDataAvailableHandler");
}

kern_return_t
IODataQueueDispatchSource::CopyDataServicedHandler(OSAction ** action,
    OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IODataQueueDispatchSource::CopyDataServicedHandler");
}

kern_return_t
IOInterruptDispatchSource::InterruptOccurred(IORPC rpc, OSAction * action,
    uint64_t count, uint64_t time, OSDispatchMethod supermethod)
{
	return ravyn_driverkit_unsupported("IOInterruptDispatchSource::InterruptOccurred");
}

void
IOServiceNotificationDispatchSource::ServiceNotificationReady(OSAction * action,
    OSDispatchMethod supermethod)
{
	ravyn_driverkit_unsupported("IOServiceNotificationDispatchSource::ServiceNotificationReady");
}

void
IOServiceStateNotificationDispatchSource::StateNotificationReady(OSAction * action,
    OSDispatchMethod supermethod)
{
	ravyn_driverkit_unsupported("IOServiceStateNotificationDispatchSource::StateNotificationReady");
}
