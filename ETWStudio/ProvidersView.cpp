// View.cpp : implementation of the CProvidersView class
//
/////////////////////////////////////////////////////////////////////////////

#include "pch.h"
#include "resource.h"
#include "ProvidersView.h"
#include <ListViewhelper.h>
#include <SortHelper.h>
#include "StringHelper.h"
#include <WTLHelper.h>
#include "EventExport.h"
#include "ProviderExport.h"
#include "AppSettings.h"

BOOL CProvidersView::PreTranslateMessage(MSG* pMsg) {
	pMsg;
	return FALSE;
}

void CProvidersView::InitProviderList() {
	Frame()->SetStatusText(3, L"Loading providers...");

	// enumerating takes up to a second and counting the events a few more, so the list
	// is filled in later, and its Events column after that
	m_LoadThread = std::jthread([this, hWnd = m_hWnd](std::stop_token stop) {
		// the MOF providers come from WMI
		auto hr = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		m_CountedProviders = EtwProvider::EnumProviders();
		m_LoadedProviders = m_CountedProviders;
		if (!stop.stop_requested())
			::PostMessage(hWnd, WM_PROVIDERS_READY, 0, 0);

		EtwProvider::LoadEventCounts(m_CountedProviders, stop);
		if (!stop.stop_requested())
			::PostMessage(hWnd, WM_EVENT_COUNTS_READY, 0, 0);
		if (SUCCEEDED(hr))
			::CoUninitialize();
	});
}

LRESULT CProvidersView::OnProvidersReady(UINT, WPARAM, LPARAM, BOOL&) {
	m_Providers.Set(std::move(m_LoadedProviders));
	ApplyFilter();		// a filter or a sort column may have been set already
	return 0;
}

void CProvidersView::FinishEventCounts() {
	if (!m_LoadThread.joinable())
		return;

	CWaitCursor wait;
	m_LoadThread.join();
	auto& providers = m_Providers.GetRealAll();
	for (size_t i = 0; i < providers.size(); i++)
		providers[i].CacheEventCount(m_CountedProviders[i].EventCount());
	m_CountedProviders = {};
	m_ProviderList.Invalidate(FALSE);
}

LRESULT CProvidersView::OnEventCountsReady(UINT, WPARAM, LPARAM, BOOL&) {
	FinishEventCounts();
	return 0;
}

LRESULT CProvidersView::OnCreate(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/) {
	m_hWndClient = m_Splitter.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN);
	m_HSplitter.Create(m_Splitter, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN);
	m_EventList.Create(m_HSplitter, rcDefault, nullptr,
		WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | LVS_OWNERDATA | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_SINGLESEL, 0, IDC_EVENTLIST);
	m_EventList.SetExtendedListViewStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_INFOTIP | LVS_EX_HEADERDRAGDROP | LVS_EX_SUBITEMIMAGES);
	m_PropList.Create(m_HSplitter, rcDefault, nullptr,
		WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | LVS_OWNERDATA | LVS_REPORT | LVS_SHOWSELALWAYS, 0, IDC_PROPLIST);
	m_PropList.SetExtendedListViewStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_INFOTIP);
	m_ProviderPane.Create(m_Splitter, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN);
	m_ProviderList.Create(m_ProviderPane, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS |
		WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | LVS_OWNERDATA | LVS_REPORT | LVS_SHOWSELALWAYS | LVS_SINGLESEL, 0, IDC_PROVIDERLIST);
	m_ProviderList.SetExtendedListViewStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_INFOTIP);

	auto cm = GetColumnManager(m_ProviderList);
	cm->AddColumn(L"Provider Name", 0, 240, ColumnType::Name);
	cm->AddColumn(L"Provider GUID", 0, 280, ColumnType::Guid);
	cm->AddColumn(L"Source", 0, 60, ColumnType::Type);
	cm->AddColumn(L"Events", LVCFMT_RIGHT, 60, ColumnType::Count);

	cm = GetColumnManager(m_EventList);
	cm->AddColumn(L"Level", 0, 150, ColumnType::Level);
	cm->AddColumn(L"Keyword", 0, 150, ColumnType::Keyword);
	cm->AddColumn(L"ID", LVCFMT_RIGHT, 60, ColumnType::Id);
	cm->AddColumn(L"Version", LVCFMT_RIGHT, 60, ColumnType::Version);
	cm->AddColumn(L"Task", 0, 200, ColumnType::Task);
	cm->AddColumn(L"OpCode", 0, 150, ColumnType::OpCode);
	cm->AddColumn(L"Message", 0, 300, ColumnType::Message);
	cm->AddColumn(L"Name", 0, 150, ColumnType::Name);
	cm->AddColumn(L"Properties", LVCFMT_RIGHT, 60, ColumnType::Count);
	cm->AddColumn(L"Channel", 0, 150, ColumnType::ChannelName);
	cm->AddColumn(L"GUID", 0, 250, ColumnType::Guid);

	// a plain edit, subclassed: the dark mode doesn't know ATL's class
	CEdit edit;
	edit.Create(m_ProviderPane, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_BORDER | ES_AUTOHSCROLL, 0, FilterId);
	m_Filter.SubclassWindow(edit);
	m_Filter.SetFont(m_ProviderList.GetFont());
	m_Filter.SetWatermark(L"Filter by name or GUID (Ctrl+Q)");
	m_ProviderPane.SetControls(m_Filter, m_ProviderList);

	{
		CImageList images;
		images.Create(16, 16, ILC_COLOR32, 8, 4);
		UINT icons[] = {
			IDI_COMPUTER, IDI_PROVIDER1, IDI_PROVIDER2
		};
		for (auto& icon : icons)
			images.AddIcon(AtlLoadIconImage(icon, 0, 16, 16));
		m_ProviderList.SetImageList(images, LVSIL_SMALL);
	}
	{
		CImageList images;
		images.Create(16, 16, ILC_COLOR32, 8, 4);
		UINT icons[] = {
			IDI_PROVIDER1, IDI_PROVIDER2, IDI_EVENT2,
			IDI_EVENT, IDI_CRITICAL, IDI_LERROR, IDI_LWARNING, IDI_LINFO, IDI_LDEBUG,
		};
		for (auto& icon : icons)
			images.AddIcon(AtlLoadIconImage(icon, 0, 16, 16));
		m_EventList.SetImageList(images, LVSIL_SMALL);
	}

	cm = GetColumnManager(m_PropList);
	cm->AddColumn(L"Name", 0, 150, ColumnType::Name);
	cm->AddColumn(L"In Type", 0, 120, ColumnType::InType);
	cm->AddColumn(L"Out Type", 0, 120, ColumnType::OutType);

	m_Splitter.SetSplitterPanes(m_ProviderPane, m_HSplitter);
	m_Splitter.SetSplitterPosPct(35);
	m_HSplitter.SetSplitterPanes(m_EventList, m_PropList);
	m_HSplitter.SetSinglePaneMode(0);
	m_HSplitter.SetSplitterPosPct(75);

	InitProviderList();

	if (auto hFont = Frame()->GetFont()) {
		BOOL bh;
		OnUpdateFont(WM_UPDATE_FONT, (WPARAM)hFont, 0, bh);
	}

	return 0;
}

LRESULT CProvidersView::OnUpdateFont(UINT, WPARAM wParam, LPARAM, BOOL&) {
	// a null font reverts the lists to the default font
	auto hFont = (HFONT)wParam;
	m_ProviderList.SetFont(hFont);
	m_EventList.SetFont(hFont);
	m_PropList.SetFont(hFont);
	m_Filter.SetFont(m_ProviderList.GetFont());
	m_ProviderPane.UpdateLayout();
	return 0;
}

LRESULT CProvidersView::OnSetFocus(UINT, WPARAM, LPARAM, BOOL&) {
	m_ProviderList.SetFocus();
	return 0;
}

LRESULT CProvidersView::OnQuickFind(WORD, WORD, HWND, BOOL&) {
	if (::GetFocus() == m_Filter)
		m_ProviderList.SetFocus();
	else
		m_Filter.SetFocus();
	return 0;
}

LRESULT CProvidersView::OnFilterNotify(WORD code, WORD, HWND, BOOL&) {
	switch (code) {
		case EN_CHANGE:		// any change (also pasting and Del, which EN_DELAYCHANGE misses); filtering is quick
			ApplyFilter();
			break;
		case CProviderFilterEdit::GoToList:
			if (m_ProviderList.GetSelectedIndex() < 0 && m_Providers.size() > 0)
				m_ProviderList.SelectItem(0);
			m_ProviderList.SetFocus();
			break;
		case EN_SETFOCUS:	// a disabled menu item disables its accelerator (Ctrl+C) too
			Frame()->UI().UIEnable(ID_EDIT_COPY, true);
			break;
		case EN_KILLFOCUS:
			Frame()->UI().UIEnable(ID_EDIT_COPY, false);
			break;
	}
	return 0;
}

LRESULT CProvidersView::OnEditCommand(WORD, WORD id, HWND, BOOL& handled) {
	// the frame's accelerators take these keys before the filter box gets them
	if (::GetFocus() != m_Filter) {
		handled = FALSE;
		return 0;
	}
	switch (id) {
		case ID_EDIT_COPY: m_Filter.Copy(); break;
		case ID_EDIT_CUT: m_Filter.Cut(); break;
		case ID_EDIT_PASTE: m_Filter.Paste(); break;
		case ID_EDIT_UNDO: m_Filter.Undo(); break;
	}
	return 0;
}

void CProvidersView::ApplyFilter() {
	CString text;
	m_Filter.GetWindowText(text);
	text.Trim();

	// filtering and sorting only touch indices: the providers stay where they are
	int index = m_ProviderList.GetSelectedIndex();
	auto selected = index >= 0 ? &m_Providers[index] : nullptr;

	if (text.IsEmpty())
		m_Providers.Filter(nullptr);
	else
		m_Providers.Filter([text](auto& provider, size_t) {
			return ::StrStrIW(provider.Name().c_str(), text) || ::StrStrIW(provider.GuidAsString().c_str(), text);
		});
	Sort(m_ProviderList);

	index = -1;
	for (int i = 0; selected && i < (int)m_Providers.size(); i++) {
		if (&m_Providers[i] == selected) {
			index = i;
			break;
		}
	}

	m_Filtering = true;
	m_ProviderList.SetItemState(-1, 0, LVIS_SELECTED | LVIS_FOCUSED);
	m_ProviderList.SetItemCount((int)m_Providers.size());
	if (index >= 0)
		m_ProviderList.SelectItem(index);		// still shown: its events stay as they are
	m_Filtering = false;

	if (index < 0) {
		m_Events.clear();
		m_EventList.SetItemCount(0);
		m_HSplitter.SetSinglePaneMode(0);
	}
	Frame()->SetStatusText(3, text.IsEmpty() ? L"" :
		std::format(L"{} of {} providers", m_Providers.size(), m_Providers.TotalSize()).c_str());
}

LRESULT CProvidersView::OnActivate(UINT, WPARAM active, LPARAM, BOOL&) {
	// other tabs don't all set it, so this one clears it on the way out
	Frame()->UI().UIEnable(ID_FILE_SAVE, active != 0);
	return 0;
}

LRESULT CProvidersView::OnFileSave(WORD, WORD, HWND, BOOL&) {
	if (m_Providers.TotalSize() == 0)		// still loading
		return 0;

	COMDLG_FILTERSPEC types[] = {
		{ L"CSV Files", L"*.csv" },
		{ L"JSON Files", L"*.json" },
	};
	CShellFileSaveDialog dlg(nullptr, FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_OVERWRITEPROMPT, L"csv", types, _countof(types));

	// what to export, under the file types
	auto& settings = AppSettings::Get();
	int selected = m_ProviderList.GetSelectedIndex();
	auto scope = (ExportScope)settings.ExportProvidersScope();
	if (scope < ExportScope::ProviderList || scope > ExportScope::Catalog || (scope == ExportScope::SelectedProvider && selected < 0))
		scope = ExportScope::ProviderList;
	enum { ScopeGroupId = 100, ScopeId };
	CComQIPtr<IFileDialogCustomize> custom(dlg.GetPtr());
	if (custom) {
		custom->StartVisualGroup(ScopeGroupId, L"Export:");
		custom->AddRadioButtonList(ScopeId);
		// the filter applies to what's exported
		auto count = m_Providers.size();
		custom->AddControlItem(ScopeId, (DWORD)ExportScope::ProviderList,
			IsFiltered() ? std::format(L"Provider list ({} shown)", count).c_str() : L"Provider list");
		if (selected >= 0)
			custom->AddControlItem(ScopeId, (DWORD)ExportScope::SelectedProvider,
				std::format(L"Events of {}", m_Providers[selected].Name()).c_str());
		custom->AddControlItem(ScopeId, (DWORD)ExportScope::Catalog, IsFiltered() ?
			std::format(L"The {} shown providers with their events (may take a while)", count).c_str() :
			L"All providers with their events (may take a while)");
		custom->SetSelectedControlItem(ScopeId, (DWORD)scope);
		custom->EndVisualGroup();
	}
	WTLHelper::SuspendHook();
	auto ok = IDOK == dlg.DoModal(m_hWnd);
	WTLHelper::ResumeHook();
	CString path;
	if (!ok || FAILED(dlg.GetFilePath(path)))
		return 0;

	DWORD item;
	if (custom && SUCCEEDED(custom->GetSelectedControlItem(ScopeId, &item))) {
		scope = (ExportScope)item;
		settings.ExportProvidersScope((int)scope);
	}
	// the extension decides; otherwise the selected file type
	auto dot = ::wcsrchr(path, L'.');
	auto ext = dot ? dot : L"";
	UINT type = 1;
	dlg.GetPtr()->GetFileTypeIndex(&type);
	bool json = ::_wcsicmp(ext, L".json") == 0 || (::_wcsicmp(ext, L".csv") != 0 && type == 2);

	switch (DoSave(path, scope, json)) {
		case CProgressDlg::Result::Failed:
			AtlMessageBox(m_hWnd, L"Failed to save the file", IDS_TITLE, MB_ICONERROR);
			break;
		case CProgressDlg::Result::Canceled:
			Frame()->SetStatusText(3, L"Export canceled");
			break;
		default:
			Frame()->SetStatusText(3, (scope == ExportScope::SelectedProvider ?
				std::format(L"Saved {} events of {} to {}", m_Events.size(), m_Providers[selected].Name(), (PCWSTR)path) :
				std::format(L"Saved {} providers to {}", m_Providers.size(), (PCWSTR)path)).c_str());
			break;
	}
	return 0;
}

CProgressDlg::Result CProvidersView::DoSave(PCWSTR path, ExportScope scope, bool json) const {
	auto writer = std::make_unique<Utf8Writer>(path);
	if (!writer->IsOpen())
		return CProgressDlg::Result::Failed;

	// the worker gets its own copies (in the displayed order): the providers cache their metadata as it's
	// looked up, and the lists keep doing that on this thread while the dialog runs
	std::vector<EtwProvider> providers;
	std::vector<EVENT_DESCRIPTOR> events;
	size_t total;
	if (scope == ExportScope::SelectedProvider) {
		providers.push_back(m_Providers[m_ProviderList.GetSelectedIndex()]);
		events = m_Events;
		total = events.size();
	}
	else {
		providers = m_Providers.GetItems();
		total = providers.size();
	}

	CProgressDlg dlg(L"Export", scope == ExportScope::SelectedProvider ? L"Exported events:" : L"Exported providers:", total,
		[&](auto const& report) {
		// MOF providers' metadata comes from WMI
		auto hr = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		bool ok = false;
		switch (scope) {
			case ExportScope::ProviderList:
				EtwProvider::LoadEventCounts(providers);		// in parallel
				ok = json ? ProviderExport::WriteProvidersJson(*writer, providers, false, report) :
					ProviderExport::WriteProviderListCsv(*writer, providers, report);
				break;
			case ExportScope::SelectedProvider:
				ok = json ? ProviderExport::WriteProviderJson(*writer, providers[0], events, report) :
					ProviderExport::WriteEventsCsv(*writer, providers[0], events, report);
				break;
			case ExportScope::Catalog:
				ok = json ? ProviderExport::WriteProvidersJson(*writer, providers, true, report) :
					ProviderExport::WriteAllEventsCsv(*writer, providers, report);
				break;
		}
		if (SUCCEEDED(hr))
			::CoUninitialize();
		return ok && writer->Flush();
	});
	auto result = dlg.Run(m_hWnd);
	if (result != CProgressDlg::Result::Done) {
		writer.reset();		// closes the file
		::DeleteFile(path);
	}
	return result;
}

CString CProvidersView::GetColumnText(HWND h, int row, int col) const {
	if (h == m_PropList)
		return GetPropertyText(row, col);

	auto tag = GetColumnManager(h)->GetColumnTag<ColumnType>(col);

	if (h == m_ProviderList) {
		auto& item = m_Providers[row];
		switch (tag) {
			case ColumnType::Name: return item.Name().c_str();
			case ColumnType::Guid: return item.GuidAsString().c_str();
			case ColumnType::Type: return item.SchemaSource() == EtwSchemaSource::Mof ? L"MOF" : L"XML";
			case ColumnType::Count:
				// never counted here: it's too slow for painting
				return item.IsEventCountCached() ? std::to_wstring(item.EventCount()).c_str() : L"";
		}
	}
	else {
		auto index = m_ProviderList.GetSelectedIndex();
		if (index >= 0) {
			auto const& event = m_Providers[index].EventInfo(m_Events[row]);
			switch (tag) {
				case ColumnType::Name: return event.EventName.c_str();
				case ColumnType::Keyword: return event.KeywordName.c_str();
				case ColumnType::Id: return std::to_wstring(event.Descriptor.Id).c_str();
				case ColumnType::Task: return event.TaskName.c_str();
				case ColumnType::OpCode: return event.OpCodeName.c_str();
				case ColumnType::Level: return std::format(L"{} ({})", event.LevelName, m_Events[row].Level).c_str();
				case ColumnType::Source: return StringHelper::DecodingSourceToString(event.DescodingSource);
				case ColumnType::Guid: return StringHelper::GuidToString(event.EventGuid).c_str();
				case ColumnType::Message: return event.EventMessage.c_str();
				case ColumnType::Count: return std::to_wstring(event.Properties.size()).c_str();
				case ColumnType::ChannelName: return event.ChannelName.c_str();
				case ColumnType::Version: return std::to_wstring(m_Events[row].Version).c_str();
			}
		}
	}
	return L"";
}

CString CProvidersView::GetPropertyText(int row, int col) const {
	auto& pi = m_Properties[row];
	switch (GetColumnManager(m_PropList)->GetColumnTag<ColumnType>(col)) {
		case ColumnType::Name: return pi.Name.c_str();
		case ColumnType::InType: return StringHelper::InTypeToString(pi.InType).c_str();
		case ColumnType::OutType: return StringHelper::OutTypeToString(pi.OutType).c_str();
	}
	return CString();
}

void CProvidersView::DoSort(const SortInfo* si) {
	if (si == nullptr)
		return;

	if (si->hWnd == m_PropList)
		return DoSortProperties(si);

	auto asc = si->SortAscending;
	auto tag = GetColumnManager(si->hWnd)->GetColumnTag<ColumnType>(si->SortColumn);

	if (si->hWnd == m_ProviderList) {
		if (m_Providers.TotalSize() == 0)
			return;		// still loading: sorted when they get here
		if (tag == ColumnType::Count)
			FinishEventCounts();	// all the counts are needed
		m_Providers.Sort([&](const auto& a1, const auto& a2) {
			switch (tag) {
				case ColumnType::Name: return SortHelper::Sort(a1.Name(), a2.Name(), asc);
				case ColumnType::Guid: return SortHelper::Sort(a1.GuidAsString(), a2.GuidAsString(), asc);
				case ColumnType::Type: return SortHelper::Sort(a1.SchemaSource(), a2.SchemaSource(), asc);
				case ColumnType::Count: return SortHelper::Sort(a1.EventCount(), a2.EventCount(), asc);
			}
			return false;
			});
	}
	else {
		auto& provider = m_Providers[m_ProviderList.GetSelectedIndex()];
		std::sort(m_Events.begin(), m_Events.end(), [&](const auto& ev1, const auto& ev2) {
			// references are stable: m_EventInfo is an unordered_map (node-based)
			auto const& e1 = provider.EventInfo(ev1);
			auto const& e2 = provider.EventInfo(ev2);
			switch (tag) {
				case ColumnType::Name: return SortHelper::Sort(e1.EventName, e2.EventName, asc);
				case ColumnType::Keyword: return SortHelper::Sort(e1.KeywordName, e2.KeywordName, asc);
				case ColumnType::Id: return SortHelper::Sort(e1.Descriptor.Id, e2.Descriptor.Id, asc);
				case ColumnType::OpCode: return SortHelper::Sort(e1.OpCodeName, e2.OpCodeName, asc);
				case ColumnType::Level: return SortHelper::Sort(ev1.Level, ev2.Level, asc);
				case ColumnType::Message: return SortHelper::Sort(e1.EventMessage, e2.EventMessage, asc);
				case ColumnType::Source: return SortHelper::Sort(e1.DescodingSource, e2.DescodingSource, asc);
				case ColumnType::Task: return SortHelper::Sort(e1.TaskName, e2.TaskName, asc);
				case ColumnType::Guid: return SortHelper::Sort(StringHelper::GuidToString(e1.EventGuid), StringHelper::GuidToString(e2.EventGuid), asc);
				case ColumnType::Count: return SortHelper::Sort(e1.Properties.size(), e2.Properties.size(), asc);
				case ColumnType::ChannelName: return SortHelper::Sort(e1.ChannelName, e2.ChannelName, asc);
				case ColumnType::Version: return SortHelper::Sort(ev1.Version, ev2.Version, asc);
			}
			return false;
			});
	}
}

void CProvidersView::DoSortProperties(const SortInfo* si) {
	auto cm = GetColumnManager(m_PropList);
	auto asc = si->SortAscending;
	auto col = cm->GetColumnTag<ColumnType>(si->SortColumn);
	auto compare = [&](auto const& p1, auto const& p2) {
		switch (col) {
			case ColumnType::Name: return SortHelper::Sort(p1.Name, p2.Name, asc);
			case ColumnType::InType: return SortHelper::Sort(p1.InType, p2.InType, asc);
			case ColumnType::OutType: return SortHelper::Sort(p1.OutType, p2.OutType, asc);
		}
		return false;
	};
	std::ranges::sort(m_Properties, compare);
}

int CProvidersView::GetRowImage(HWND h, int row, int col) const {
	if (h == m_PropList)
		return -1;

	if (h == m_ProviderList) {
		return m_Providers[row].SchemaSource() == EtwSchemaSource::Xml ? 1 : 0;
	}
	else if (GetColumnManager(h)->GetColumnTag<ColumnType>(col) == ColumnType::Level) {
		return 3 + m_Events[row].Level;
	}
	return -1;
}

void CProvidersView::OnStateChanged(HWND h, int from, int to, UINT oldState, UINT newState) {
	if (m_Filtering && h == m_ProviderList)
		return;

	if (h == m_EventList && (newState & LVIS_SELECTED) && to == from) {
		//
		// get properties of selected event
		//
		int index = m_ProviderList.GetSelectedIndex();
		if (index < 0) {
			m_HSplitter.SetSinglePaneMode(0);
		}
		else {
			m_Properties = m_Providers[index].EventInfo(m_Events[from]).Properties;
			m_PropList.SetItemCount((int)m_Properties.size());
			Sort(m_PropList);
			m_HSplitter.SetSinglePaneMode(-1);
		}
	}
	else if (h == m_ProviderList && (newState & LVIS_SELECTED)) {
		int index = m_ProviderList.GetSelectedIndex();
		if (index < 0) {
			m_Events.clear();
			m_EventList.SetItemCount(0);
		}
		else {
			m_Events = m_Providers[index].GetProviderEvents();
			m_EventList.SetItemCount((int)m_Events.size());
			Sort(m_EventList);
		}
		m_HSplitter.SetSinglePaneMode(0);
	}
}

