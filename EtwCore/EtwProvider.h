#pragma once

#include <tdh.h>
#include <vector>
#include <string>
#include <memory>
#include <unordered_map>
#include <span>
#include <stop_token>

enum class EtwSchemaSource {
	Xml = 0,
	Mof = 1,
};

enum class EtwPropertyFlags {
	None = 0,
	Struct = 0x1,				// Type is struct.
	ParamLength = 0x2,			// Length field is index of param with length.
	ParamCount = 0x4,			// Count field is index of param with count.
	WBEMXmlFragment = 0x8,		// WBEM extension flag for property.
	ParamFixedLength = 0x10,	// Length of the parameter is fixed.
	ParamFixedCount = 0x20,		// Count of the parameter is fixed.
	HasTags = 0x40,				// The Tags field has been initialized.
	HasCustomSchema = 0x80,		// Type is described with a custom schema.
};
DEFINE_ENUM_FLAG_OPERATORS(EtwPropertyFlags);

struct EtwEventProperty {
	EtwPropertyFlags Flags;
	std::wstring Name;
	USHORT InType;
	USHORT OutType;
	std::wstring MapName;
};

enum class EtwDecodingSource {
	XMLFile,
	Wbem,
	WPP,
	Tlg,
	Max
};

struct EtwEventInfo {
	GUID ProviderGuid;
	GUID EventGuid;
	EVENT_DESCRIPTOR Descriptor;
	EtwDecodingSource DescodingSource;
	std::wstring ProviderName;
	std::wstring LevelName;
	std::wstring ChannelName;
	std::wstring KeywordName;
	std::wstring TaskName;
	std::wstring OpCodeName;
	std::wstring ProviderMessage;
	std::wstring EventMessage;
	std::wstring EventName;
	std::wstring EventAttributes;
	std::vector<BYTE> BinaryXML;
	ULONG Tags;
	std::vector<EtwEventProperty> Properties;
};

enum class EtwFieldType {
	KeywordInformation,
	LevelInformation,
	ChannelInformation,
	TaskInformation,
	OpcodeInformation,
};

struct EtwFieldInfo {
	EtwFieldType Type;
	std::wstring Name;
	std::wstring Desc;
	ULONGLONG Value;
};

class EtwProvider final {
public:
	EtwProvider(GUID const& guid, PCWSTR name, EtwSchemaSource source);

	static std::vector<EtwProvider> EnumProviders(bool sort = false);
	static std::vector<std::unique_ptr<EtwProvider>> EnumProviders2(bool sort = false);

	const std::wstring& Name() const;
	const std::wstring& GuidAsString() const;
	const GUID& Guid() const;
	EtwSchemaSource SchemaSource() const;
	std::vector<EVENT_DESCRIPTOR> const& GetProviderEvents() const;
	EtwEventInfo const& EventInfo(const EVENT_DESCRIPTOR& desc) const;
	int32_t EventCount() const;
	// true if EventCount() is cached, so that calling it is cheap
	bool IsEventCountCached() const;
	// caches a count computed on another copy of this provider
	void CacheEventCount(int32_t count) const;
	// computes and caches EventCount() for all providers, in parallel. A stop request skips
	// the providers not started yet
	static void LoadEventCounts(std::span<const EtwProvider> providers, std::stop_token stop = {});

	std::vector<EtwFieldInfo> FieldInfo(EtwFieldType type) const;

private:
	int32_t MofEventCount() const;
	// returns a thread-local buffer holding the provider's events, or nullptr on failure
	PROVIDER_EVENT_INFO const* EnumManifestEvents() const;

	//
	// MOF providers have no TDH enumeration API, so the schema is walked once out of
	// the root\WMI class hierarchy and cached into m_Events / m_EventInfo, which lets
	// EventCount / GetProviderEvents / EventInfo behave the same for both sources.
	//
	bool BuildMofSchema() const;

	GUID m_Guid;
	std::wstring m_name, m_GuidString;
	EtwSchemaSource m_Source;
	mutable std::vector<EVENT_DESCRIPTOR> m_Events;
	mutable int32_t m_EventCount{ -1 };
	mutable std::unordered_map<ULONG, EtwEventInfo> m_EventInfo;
	mutable bool m_MofSchemaBuilt{ false };
};

