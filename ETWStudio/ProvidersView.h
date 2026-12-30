// View.h : interface of the CProvidersView class
//
/////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Interfaces.h"
#include <FrameView.h>
#include <CustomSplitterWindow.h>
#include <VirtualListView.h>
#include "EtwProvider.h"
#include <QuickFindEdit.h>
#include <SortedFilteredVector.h>
#include "ProgressDlg.h"
#include <thread>

// the provider filter box: Esc clears it; Enter, Down (or Esc when it's empty) move on to the list,
// reported to the parent as WM_COMMAND with the GoToList notification code
class CProviderFilterEdit : public CQuickFindEdit {
public:
	enum { GoToList = 0x4001 };

	BEGIN_MSG_MAP(CProviderFilterEdit)
		MESSAGE_HANDLER(WM_KEYDOWN, OnKeyDown)
		MESSAGE_HANDLER(WM_CHAR, OnChar)
		CHAIN_MSG_MAP(CQuickFindEdit)
	END_MSG_MAP()

private:
	void Notify() {
		GetParent().SendMessage(WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(), GoToList), (LPARAM)m_hWnd);
	}
	LRESULT OnKeyDown(UINT, WPARAM key, LPARAM, BOOL& handled) {
		if (key == VK_RETURN || key == VK_DOWN)
			Notify();
		else
			handled = FALSE;
		return 0;
	}
	LRESULT OnChar(UINT, WPARAM ch, LPARAM, BOOL& handled) {
		if (ch == VK_ESCAPE && GetWindowTextLength() == 0)
			Notify();
		else
			handled = ch == VK_RETURN;	// handled on key down (no beep)
		return 0;
	}
};

// the left side of the view: the filter box above the provider list. Both are created by the view,
// which gets their notifications
class CProviderListPane : public CWindowImpl<CProviderListPane> {
public:
	DECLARE_WND_CLASS_EX(L"ETWStudioProviderListPane", 0, -1)

	void SetControls(HWND hEdit, HWND hList) {
		m_Edit = hEdit;
		m_List = hList;
		UpdateLayout();
	}

	void UpdateLayout() {
		if (!m_Edit || !m_List)
			return;
		CRect rc;
		GetClientRect(&rc);
		CClientDC dc(m_Edit);
		auto hOldFont = dc.SelectFont(m_Edit.GetFont());
		TEXTMETRIC tm;
		dc.GetTextMetrics(&tm);
		dc.SelectFont(hOldFont);
		int height = tm.tmHeight + 8;
		m_Edit.MoveWindow(0, 0, rc.Width(), height);
		m_List.MoveWindow(0, height, rc.Width(), (std::max)(0, rc.Height() - height));
	}

	BEGIN_MSG_MAP(CProviderListPane)
		MESSAGE_HANDLER(WM_SIZE, OnSize)
		MESSAGE_HANDLER(WM_ERASEBKGND, OnEraseBkgnd)
		FORWARD_NOTIFICATIONS()
	END_MSG_MAP()

private:
	LRESULT OnSize(UINT, WPARAM, LPARAM, BOOL&) {
		UpdateLayout();
		return 0;
	}
	LRESULT OnEraseBkgnd(UINT, WPARAM, LPARAM, BOOL&) {
		return 1;	// covered by the controls
	}

	CEdit m_Edit;
	CListViewCtrl m_List;
};

class CProvidersView :
	public CFrameView<CProvidersView, IMainFrame>,
	public CVirtualListView<CProvidersView> {
public:
	using CFrameView::CFrameView;

	BOOL PreTranslateMessage(MSG* pMsg);

	CString GetColumnText(HWND, int row, int col) const;
	CString GetPropertyText(int row, int col) const;
	void DoSort(const SortInfo* si);
	void DoSortProperties(const SortInfo* si);
	int GetRowImage(HWND, int row, int col) const;
	void OnStateChanged(HWND, int from, int to, UINT oldState, UINT newState);
	//BOOL OnDoubleClickList(HWND h, int row, int col, POINT const& pt);

	BEGIN_MSG_MAP(CProvidersView)
		MESSAGE_HANDLER(WM_SETFOCUS, OnSetFocus)
		MESSAGE_HANDLER(WM_ACTIVATE, OnActivate)
		MESSAGE_HANDLER(WM_CREATE, OnCreate)
		MESSAGE_HANDLER(WM_UPDATE_FONT, OnUpdateFont)
		MESSAGE_HANDLER(WM_PROVIDERS_READY, OnProvidersReady)
		MESSAGE_HANDLER(WM_EVENT_COUNTS_READY, OnEventCountsReady)
		COMMAND_ID_HANDLER(FilterId, OnFilterNotify)
		CHAIN_MSG_MAP(CVirtualListView<CProvidersView>)
		CHAIN_MSG_MAP(BaseFrame)
	ALT_MSG_MAP(1)
		COMMAND_ID_HANDLER(ID_VIEW_QUICKFIND, OnQuickFind)
		COMMAND_ID_HANDLER(ID_FILE_SAVE, OnFileSave)
		COMMAND_ID_HANDLER(ID_EDIT_COPY, OnEditCommand)
		COMMAND_ID_HANDLER(ID_EDIT_CUT, OnEditCommand)
		COMMAND_ID_HANDLER(ID_EDIT_PASTE, OnEditCommand)
		COMMAND_ID_HANDLER(ID_EDIT_UNDO, OnEditCommand)
	END_MSG_MAP()

private:
	enum class ColumnType {
		Name,
		Guid,
		Type, InType, OutType,
		Count,
		Keyword, Task, OpCode, Level, Message, Id, Source, ChannelName, Version,
	};
	
	// posted by the loading thread: first the providers (without their event counts), then the counts
	static constexpr UINT WM_PROVIDERS_READY = WM_APP + 202;
	static constexpr UINT WM_EVENT_COUNTS_READY = WM_APP + 203;

	// starts the loading thread
	void InitProviderList();
	// waits for the loading thread (if it's still running) and takes the event counts.
	// The providers must be here already
	void FinishEventCounts();
	// shows the providers with the filter box's text in their name or GUID
	void ApplyFilter();
	bool IsFiltered() const {
		return m_Providers.size() != m_Providers.TotalSize();
	}

	// what File > Save exports
	enum class ExportScope { ProviderList = 1, SelectedProvider, Catalog };
	CProgressDlg::Result DoSave(PCWSTR path, ExportScope scope, bool json) const;

	// Handler prototypes (uncomment arguments if needed):
	//	LRESULT MessageHandler(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/)
	//	LRESULT CommandHandler(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/)
	//	LRESULT NotifyHandler(int /*idCtrl*/, LPNMHDR /*pnmh*/, BOOL& /*bHandled*/)

	LRESULT OnCreate(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnUpdateFont(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnProvidersReady(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnEventCountsReady(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnSetFocus(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnQuickFind(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnFileSave(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnActivate(UINT /*uMsg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, BOOL& /*bHandled*/);
	LRESULT OnFilterNotify(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);
	LRESULT OnEditCommand(WORD /*wNotifyCode*/, WORD /*wID*/, HWND /*hWndCtl*/, BOOL& /*bHandled*/);

	enum { FilterId = 0x5001 };

	CCustomSplitterWindow m_Splitter;
	CCustomHorSplitterWindow m_HSplitter;
	CListViewCtrl m_EventList;
	CListViewCtrl m_PropList;
	CProviderListPane m_ProviderPane;
	CListViewCtrl m_ProviderList;
	CProviderFilterEdit m_Filter;
	SortedFilteredVector<EtwProvider> m_Providers;
	std::vector<EVENT_DESCRIPTOR> m_Events;
	std::vector<EtwEventProperty> m_Properties;
	bool m_Filtering{ false };	// the provider list is being refilled: its selection changes are not the user's
	// from the loading thread, which doesn't touch it after posting WM_PROVIDERS_READY
	std::vector<EtwProvider> m_LoadedProviders;
	// the loading thread's own copies (the providers' caches aren't thread safe), in the order of
	// m_Providers.GetRealAll(). Not to be touched while the thread runs
	std::vector<EtwProvider> m_CountedProviders;
	std::jthread m_LoadThread;		// last: stopped and joined before the rest is destroyed
};
