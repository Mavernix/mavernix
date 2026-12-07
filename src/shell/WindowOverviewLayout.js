// Where windows go in the window overview. Each program's windows group
// together near where they sit on screen (spatial macOS Mission Control
// layout, independent of focus order). Groups stand in rows ordered
// top-to-bottom and left-to-right; all windows share one scale capped by
// the theme.

.pragma library

const MOST_GROUPS_IN_A_ROW = 3

function clamp(value, low, high) {
    return Math.max(low, Math.min(high, value))
}

function boundsOf(windows) {
    let left = Infinity, top = Infinity, right = -Infinity, bottom = -Infinity
    for (const window of windows) {
        left = Math.min(left, window.x)
        top = Math.min(top, window.y)
        right = Math.max(right, window.x + window.width)
        bottom = Math.max(bottom, window.y + window.height)
    }
    return { x: left, y: top, width: right - left, height: bottom - top }
}

// Separate nearly-identical stacked windows of the same app so none is completely
// hidden behind another, while keeping already-separated windows at their true offsets.
function spreadStacked(windows) {
    if (windows.length <= 1) {
        return windows.map(w => ({ x: w.x, y: w.y, width: w.width, height: w.height, id: w.id }))
    }
    const items = windows.map(w => ({ x: w.x, y: w.y, width: w.width, height: w.height, id: w.id }))
    const used = new Array(items.length).fill(false)
    for (let i = 0; i < items.length; i++) {
        if (used[i]) {
            continue
        }
        const cluster = [i]
        used[i] = true
        for (let j = i + 1; j < items.length; j++) {
            if (used[j]) {
                continue
            }
            if (Math.abs(items[j].x - items[i].x) < 36
                && Math.abs(items[j].y - items[i].y) < 36
                && Math.abs(items[j].width - items[i].width) < 72
                && Math.abs(items[j].height - items[i].height) < 72) {
                cluster.push(j)
                used[j] = true
            }
        }
        if (cluster.length > 1) {
            const stepX = 56
            const stepY = 36
            const mid = (cluster.length - 1) / 2
            for (let k = 0; k < cluster.length; k++) {
                const idx = cluster[k]
                items[idx].x += (k - mid) * stepX
                items[idx].y += (k - mid) * stepY
            }
        }
    }
    return items
}

// One group per program, sorted canonically by spatial screen position:
// [{ appId, windows, bounds, cx, cy }].
function grouped(windows, screen) {
    const byApp = {}
    const groups = []
    for (const window of windows) {
        let group = byApp[window.appId]
        if (group === undefined) {
            group = { appId: window.appId, rawWindows: [] }
            byApp[window.appId] = group
            groups.push(group)
        }
        group.rawWindows.push(window)
    }

    const fallbackBounds = boundsOf(windows)
    const refX = (screen && screen.width > 0) ? screen.x : fallbackBounds.x
    const refY = (screen && screen.height > 0) ? screen.y : fallbackBounds.y
    const refW = (screen && screen.width > 0) ? screen.width : Math.max(1, fallbackBounds.width)
    const refH = (screen && screen.height > 0) ? screen.height : Math.max(1, fallbackBounds.height)

    for (const group of groups) {
        const rawBounds = boundsOf(group.rawWindows)
        group.windows = spreadStacked(group.rawWindows)
        group.bounds = boundsOf(group.windows)
        group.cx = rawBounds.x + rawBounds.width / 2
        group.cy = rawBounds.y + rawBounds.height / 2
        group.nx = clamp((group.cx - refX) / refW, 0, 1)
        group.ny = clamp((group.cy - refY) / refH, 0, 1)
    }

    // Order top-to-bottom then left-to-right regardless of focus history.
    groups.sort((a, b) => (a.ny - b.ny) || (a.nx - b.nx) || (a.appId < b.appId ? -1 : a.appId > b.appId ? 1 : 0))
    return groups
}

function sortedByX(groups) {
    return groups.slice().sort((a, b) =>
        (a.nx - b.nx) || (a.ny - b.ny) || (a.appId < b.appId ? -1 : a.appId > b.appId ? 1 : 0))
}

function inRows(groups, rowCount) {
    const perRow = Math.ceil(groups.length / rowCount)
    const rows = []
    for (let first = 0; first < groups.length; first += perRow) {
        rows.push(sortedByX(groups.slice(first, first + perRow)))
    }
    return rows
}

function splitAtLargestYGaps(groups, rowCount) {
    if (rowCount <= 1 || groups.length <= rowCount) {
        return groups.map(g => [g])
    }
    const gaps = []
    for (let i = 0; i < groups.length - 1; i++) {
        gaps.push({ index: i + 1, gap: groups[i + 1].ny - groups[i].ny })
    }
    gaps.sort((a, b) => b.gap - a.gap)
    const cuts = gaps.slice(0, rowCount - 1).map(g => g.index).sort((a, b) => a - b)
    const rows = []
    let prev = 0
    for (const cut of cuts) {
        rows.push(sortedByX(groups.slice(prev, cut)))
        prev = cut
    }
    rows.push(sortedByX(groups.slice(prev)))
    return rows
}

function candidateRowSplits(groups, rowCount) {
    if (rowCount === 1) {
        return [[sortedByX(groups)]]
    }
    if (rowCount === 2) {
        const candidates = []
        const start = groups.length > 14 ? Math.max(1, Math.floor(groups.length / 2) - 3) : 1
        const end = groups.length > 14 ? Math.min(groups.length - 1, Math.ceil(groups.length / 2) + 3) : groups.length - 1
        for (let k = start; k <= end; k++) {
            candidates.push([sortedByX(groups.slice(0, k)), sortedByX(groups.slice(k))])
        }
        return candidates
    }
    const balanced = inRows(groups, rowCount)
    const gapBased = splitAtLargestYGaps(groups, rowCount)
    return [balanced, gapBased]
}

function scaleThatFits(rows, area, gap) {
    let widest = 0
    let heightOfAll = 0
    let mostInARow = 0
    for (const row of rows) {
        let rowW = 0
        let rowH = 0
        for (const group of row) {
            rowW += group.bounds.width
            rowH = Math.max(rowH, group.bounds.height)
        }
        widest = Math.max(widest, rowW)
        heightOfAll += rowH
        mostInARow = Math.max(mostInARow, row.length)
    }
    const acrossScale = (area.width - gap * (mostInARow - 1)) / Math.max(1, widest)
    const downScale = (area.height - gap * (rows.length - 1)) / Math.max(1, heightOfAll)
    return Math.min(acrossScale, downScale)
}

function evaluateLayout(rows, area, mostScale, gap, groupCount) {
    const scale = Math.min(scaleThatFits(rows, area, gap), mostScale)
    if (scale <= 0) {
        return null
    }

    const rowHeights = rows.map(row => Math.max(...row.map(g => g.bounds.height)) * scale)
    const heightOfAll = rowHeights.reduce((sum, h) => sum + h, 0) + gap * (rows.length - 1)
    const slackY = Math.max(0, area.height - heightOfAll)

    // Base centered vertical start, gently nudged toward average screen Y when slack exists.
    let rowTop = area.y + slackY / 2
    if (slackY > 0) {
        let sumDy = 0
        let n = 0
        let curTop = rowTop
        rows.forEach((row, r) => {
            const rh = rowHeights[r]
            for (const g of row) {
                const gh = g.bounds.height * scale
                const gCy = curTop + rh - gh / 2
                const targetCy = area.y + g.ny * area.height
                sumDy += (targetCy - gCy)
                n += 1
            }
            curTop += rh + gap
        })
        const pull = rows.length === 1 ? 0.5 : 0.65
        rowTop = clamp(rowTop + (sumDy / Math.max(1, n)) * pull, area.y, area.y + slackY)
    }

    let cost = 0
    const rowBoxes = []
    let curTop = rowTop
    rows.forEach((row, rowNumber) => {
        const rowWidth = row.reduce((sum, g) => sum + g.bounds.width * scale, 0) + gap * (row.length - 1)
        const slackX = Math.max(0, area.width - rowWidth)
        let groupLeft = area.x + slackX / 2

        if (slackX > 0) {
            let sumDx = 0
            let curLeft = groupLeft
            for (const g of row) {
                const gw = g.bounds.width * scale
                const gCx = curLeft + gw / 2
                const targetCx = area.x + g.nx * area.width
                sumDx += (targetCx - gCx)
                curLeft += gw + gap
            }
            const pull = groupCount === 1 ? 0.45 : 0.75
            groupLeft = clamp(groupLeft + (sumDx / row.length) * pull, area.x, area.x + slackX)
        }

        const placements = []
        for (const group of row) {
            const width = group.bounds.width * scale
            const height = group.bounds.height * scale
            // Groups stand on their row's bottom line, so their names are level.
            const groupTop = curTop + rowHeights[rowNumber] - height
            const cx = groupLeft + width / 2
            const cy = groupTop + height / 2
            const targetCx = area.x + group.nx * area.width
            const targetCy = area.y + group.ny * area.height
            const dx = cx - targetCx
            const dy = cy - targetCy
            cost += dx * dx + dy * dy
            placements.push({ group: group, x: groupLeft, y: groupTop, width: width, height: height })
            groupLeft += width + gap
        }
        rowBoxes.push(placements)
        curTop += rowHeights[rowNumber] + gap
    })

    return { scale: scale, cost: cost, rows: rows, rowBoxes: rowBoxes }
}

// `windows` are { id, appId, x, y, width, height } in screen points.
// Optional `screenRect` is { x, y, width, height } of the screen in points.
// Returns { scale, places, groups }: `places[id]` is a window's rectangle in
// the overview, `groups` each group's [{ appId, x, y, width, height }].
function place(windows, area, mostScale, gap, screenRect) {
    const groups = grouped(windows, screenRect)
    if (groups.length === 0) {
        return { scale: mostScale, places: {}, groups: [] }
    }

    const mostRows = Math.ceil(groups.length / MOST_GROUPS_IN_A_ROW) + 1
    const maxRows = Math.min(mostRows, groups.length)
    const candidates = []
    let maxScale = 0

    for (let rowCount = 1; rowCount <= maxRows; rowCount++) {
        for (const candidateRows of candidateRowSplits(groups, rowCount)) {
            const evaluated = evaluateLayout(candidateRows, area, mostScale, gap, groups.length)
            if (evaluated !== null) {
                candidates.push(evaluated)
                maxScale = Math.max(maxScale, evaluated.scale)
            }
        }
    }

    // Refine top candidates with cross-row pairwise swaps when it keeps scale within 90%
    // of maxScale and reduces screen displacement.
    let best = null
    const minAcceptableScale = maxScale * 0.90
    for (let candidate of candidates) {
        if (candidate.scale < minAcceptableScale) {
            continue
        }
        let improved = true
        while (improved && candidate.rows.length > 1) {
            improved = false
            for (let r1 = 0; r1 < candidate.rows.length && !improved; r1++) {
                for (let r2 = r1 + 1; r2 < candidate.rows.length && !improved; r2++) {
                    for (let i = 0; i < candidate.rows[r1].length && !improved; i++) {
                        for (let j = 0; j < candidate.rows[r2].length; j++) {
                            const nextRows = candidate.rows.map(r => r.slice())
                            const tmp = nextRows[r1][i]
                            nextRows[r1][i] = nextRows[r2][j]
                            nextRows[r2][j] = tmp
                            nextRows[r1] = sortedByX(nextRows[r1])
                            nextRows[r2] = sortedByX(nextRows[r2])
                            const swapped = evaluateLayout(nextRows, area, mostScale, gap, groups.length)
                            if (swapped !== null && swapped.scale >= minAcceptableScale && swapped.cost + 1 < candidate.cost) {
                                candidate = swapped
                                improved = true
                                break
                            }
                        }
                    }
                }
            }
        }
        if (best === null || candidate.cost < best.cost - 1 || (Math.abs(candidate.cost - best.cost) <= 1 && candidate.scale > best.scale)) {
            best = candidate
        }
    }

    if (best === null) {
        best = evaluateLayout([sortedByX(groups)], area, mostScale, gap, groups.length)
    }

    const places = {}
    const placedGroups = []
    for (const placements of best.rowBoxes) {
        for (const p of placements) {
            for (const window of p.group.windows) {
                places[window.id] = {
                    x: p.x + (window.x - p.group.bounds.x) * best.scale,
                    y: p.y + (window.y - p.group.bounds.y) * best.scale,
                    width: window.width * best.scale,
                    height: window.height * best.scale
                }
            }
            placedGroups.push({ appId: p.group.appId, x: p.x, y: p.y, width: p.width, height: p.height })
        }
    }

    return { scale: best.scale, places: places, groups: placedGroups }
}
