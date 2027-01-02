// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit
import PDFKit

/// Search works the way classic Preview does: typing shows the options bar
/// ("Sort by: Search Rank / Page Order", "Found on N pages", previous/next,
/// Done), turns the sidebar into page-grouped results with thumbnails and
/// snippets, and highlights every match on the page in yellow.
extension QuartoAtelier {
    func wireSearchBar() {
        let bar = quartoStageView.quartoLookupStripView
        bar.onSortChanged = { [weak self] index in self?.quartoLookupSortChanged(index) }
        bar.onPrevious = { [weak self] in self?.quartoPrevLookupHit() }
        bar.onNext = { [weak self] in self?.quartoNextLookupHit() }
        bar.onDone = { [weak self] in self?.quartoEndLookup(restoreSidebar: true, clearField: true) }
    }

    func quartoLookupTextChanged(_ text: String) {
        let query = text.trimmingCharacters(in: .whitespacesAndNewlines)
        quartoLookupNeedle = query
        quartoLookupCooldown?.cancel()
        if query.isEmpty {
            if quartoLookupActive { quartoEndLookup(restoreSidebar: true, clearField: false) }
            return
        }
        if !quartoLookupActive { quartoEnterLookup() }
        let work = DispatchWorkItem { [weak self] in self?.quartoRunLookup(query) }
        quartoLookupCooldown = work
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.12, execute: work)
    }

    func quartoLookupSubmitted(_ text: String) {
        let query = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !query.isEmpty else { return }
        quartoLookupNeedle = query
        quartoLookupCooldown?.cancel()
        if !quartoLookupActive { quartoEnterLookup() }
        quartoRunLookup(query)
    }

    private func quartoEnterLookup() {
        quartoStashedRail = (quartoRailOpen, quartoRail.mode)
        quartoLookupActive = true
        quartoLookupSortOrder = 0
        quartoLookupIndex = nil
        quartoLookupHits = []
        quartoLookupSelected = -1
        quartoRailOpen = true
        quartoLookupStripOpen = true
        quartoArrangeStage()
        quartoRail.quartoStartLookup(results: [], selectedRow: -1, totalMatches: 0, sortIndex: 0, query: quartoLookupNeedle)
        quartoStageView.quartoLookupStripView.isHidden = false
        quartoStageView.quartoLookupStripView.update(foundPages: 0, currentPageResult: -1, sortIndex: 0)
        quartoArrangeStage()
    }

    private func quartoRunLookup(_ query: String) {
        guard quartoLookupActive, query == quartoLookupNeedle else { return }
        var results = QuartoLookupIndex(query: query, matches: [], pageResults: [])
        if let pdf = quartoManuscriptDoc.pdfDocument, !pdf.isLocked {
            let matches = pdf.findString(query, withOptions: [.caseInsensitive])
            results = QuartoLookupIndex.build(query: query, matches: matches, document: pdf)
            quartoVellum?.quartoLookupGlow = matches
        } else {
            quartoVellum?.quartoLookupGlow = []
        }
        quartoLookupIndex = results
        quartoLookupHits = results.sorted(byRank: quartoLookupSortOrder == 0)
        let row: Int
        if let existing = quartoLookupHits.firstIndex(where: { $0.quartoLeafIndex == quartoLeafIndex }) {
            row = existing
        } else {
            row = quartoLookupHits.isEmpty ? -1 : 0
        }
        quartoLookupSelected = row
        quartoRail.quartoStartLookup(results: quartoLookupHits, selectedRow: row, totalMatches: results.matches.count,
                                sortIndex: quartoLookupSortOrder, query: query)
        quartoStageView.quartoLookupStripView.isHidden = false
        quartoStageView.quartoLookupStripView.update(foundPages: quartoLookupHits.count, currentPageResult: row, sortIndex: quartoLookupSortOrder)
        quartoStageView.needsLayout = true
        if row >= 0 {
            quartoJumpToLookupRow(row)
        }
    }

    func quartoJumpToLookupRow(_ row: Int) {
        guard quartoLookupHits.indices.contains(row) else { return }
        quartoLookupSelected = row
        let result = quartoLookupHits[row]
        quartoRail.quartoSyncLookupSelection(row: row, sortIndex: quartoLookupSortOrder, totalPages: quartoLookupHits.count)
        quartoStageView.quartoLookupStripView.update(foundPages: quartoLookupHits.count, currentPageResult: row, sortIndex: quartoLookupSortOrder)
        guard let canvas = quartoVellum, let match = result.matches.first else { return }
        quartoMuteLeafTracking = true
        canvas.go(to: match)
        quartoMuteLeafTracking = false
        quartoLeafIndex = result.quartoLeafIndex
        saveLastPage()
        quartoRefreshHeadline()
        quartoRail.quartoHighlightLeaf(quartoLeafIndex)
        quartoStageView.quartoLedger.setPageIndex(quartoLeafIndex)
        quartoRail.quartoMarkLeaf(quartoLeafIndex)
    }

    func quartoAlignLookupToLeaf() {
        guard quartoLookupActive else { return }
        if let row = quartoLookupHits.firstIndex(where: { $0.quartoLeafIndex == quartoLeafIndex }) {
            quartoLookupSelected = row
            quartoRail.quartoSyncLookupSelection(row: row, sortIndex: quartoLookupSortOrder, totalPages: quartoLookupHits.count)
            quartoStageView.quartoLookupStripView.update(foundPages: quartoLookupHits.count, currentPageResult: row, sortIndex: quartoLookupSortOrder)
        } else {
            quartoStageView.quartoLookupStripView.update(foundPages: quartoLookupHits.count, currentPageResult: quartoLookupSelected, sortIndex: quartoLookupSortOrder)
        }
    }

    func quartoPrevLookupHit() {
        guard quartoLookupHits.indices.contains(quartoLookupSelected - 1) else { return }
        quartoJumpToLookupRow(quartoLookupSelected - 1)
    }

    func quartoNextLookupHit() {
        guard quartoLookupHits.indices.contains(quartoLookupSelected + 1) else { return }
        quartoJumpToLookupRow(quartoLookupSelected + 1)
    }

    func quartoLookupSortChanged(_ index: Int) {
        quartoLookupSortOrder = index
        guard quartoLookupActive, let results = quartoLookupIndex else { return }
        quartoLookupHits = results.sorted(byRank: index == 0)
        let row = quartoLookupHits.firstIndex(where: { $0.quartoLeafIndex == quartoLeafIndex }) ?? (quartoLookupHits.isEmpty ? -1 : 0)
        quartoLookupSelected = row
        quartoRail.quartoStartLookup(results: quartoLookupHits, selectedRow: row, totalMatches: results.matches.count,
                                sortIndex: index, query: quartoLookupNeedle)
        quartoStageView.quartoLookupStripView.update(foundPages: quartoLookupHits.count, currentPageResult: row, sortIndex: index)
        if row >= 0 { quartoJumpToLookupRow(row) }
    }

    func quartoEndLookup(restoreSidebar: Bool, clearField: Bool) {
        quartoLookupCooldown?.cancel()
        quartoLookupCooldown = nil
        guard quartoLookupActive || clearField else { return }
        let wasSearching = quartoLookupActive
        quartoLookupActive = false
        quartoLookupNeedle = ""
        quartoLookupIndex = nil
        quartoLookupHits = []
        quartoLookupSelected = -1
        quartoVellum?.quartoLookupGlow = []
        if clearField { quartoStageView.quartoRibbonBarView.setSearchText("") }
        quartoRail.quartoEndLookup()
        quartoLookupStripOpen = false
        quartoStageView.quartoLookupStripView.isHidden = true
        if wasSearching, restoreSidebar, let state = quartoStashedRail {
            quartoRailOpen = state.visible
            quartoRail.show(mode: state.mode)
        }
        quartoStashedRail = nil
        quartoArrangeStage()
        if clearField {
            window?.makeFirstResponder(quartoVellum ?? quartoRaster?.documentView)
            window?.endEditing(for: nil)
        }
        quartoRail.quartoHighlightLeaf(quartoLeafIndex)
        quartoRail.quartoMarkLeaf(quartoLeafIndex)
        quartoStageView.quartoLedger.reload()
        quartoRefreshHeadline()
    }
}
