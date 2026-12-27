.pragma library
// The user's own order of the application grid, and its folders.
//
// It is kept as [app_grid] order: a list of desktop entry IDs and folders,
//   ["foot", { folder: "f1", name: "Games", apps: ["chess", "go"] }]
// Programs that are not installed (any more) or are hidden keep their place
// in it, and so do folders while folders are switched off: only what the
// user moves changes. Nothing here changes a list it is given.

function copied(order) {
    return order.map(one => typeof one === "string" ? one : Object.assign({}, one, { apps: one.apps.slice() }))
}

function idOf(one) {
    return typeof one === "string" ? one : one.folder
}

// The kept order, tidied, with every program of `ids` in it that it lacks:
// a new program comes last.
function complete(kept, ids) {
    const order = []
    const seen = new Set()
    const take = id => {
        if (typeof id !== "string" || seen.has(id)) {
            return false
        }
        seen.add(id)
        return true
    }
    for (const one of Array.isArray(kept) ? kept : []) {
        if (typeof one === "string") {
            if (take(one)) {
                order.push(one)
            }
        } else if (one !== null && typeof one === "object" && Array.isArray(one.apps) && take(one.folder)) {
            const apps = one.apps.filter(take)
            if (apps.length > 0) {
                order.push({ folder: one.folder, name: String(one.name ?? ""), apps: apps })
            }
        }
    }
    return order.concat(ids.filter(take))
}

// What the grid shows: { id, entry } for a program, { id, name, entries } for
// a folder. `entries` holds the programs there are by ID, `folders` says
// whether to show folders or their programs one by one.
function shown(order, entries, folders) {
    const items = []
    for (const one of order) {
        const ids = (typeof one === "string" ? [one] : one.apps).filter(id => entries[id] !== undefined)
        if (folders && ids.length > 1) {
            items.push({ id: one.folder, name: one.name, entries: ids.map(id => entries[id]) })
        } else {
            items.push(...ids.map(id => ({ id: id, entry: entries[id] })))
        }
    }
    return items
}

// Takes a program or folder out of `order` (changed in place) and returns it.
// A folder left with one program becomes that program.
function takeFrom(order, id) {
    for (let place = 0; place < order.length; place++) {
        const one = order[place]
        if (idOf(one) === id) {
            return order.splice(place, 1)[0]
        }
        if (typeof one !== "string" && one.apps.includes(id)) {
            one.apps.splice(one.apps.indexOf(id), 1)
            if (one.apps.length === 1) {
                order[place] = one.apps[0]
            }
            return id
        }
    }
    return undefined
}

// Where `id` stands, or the folder it is in; the end if it is nowhere.
function placeOf(order, id) {
    const place = order.findIndex(one => idOf(one) === id || (typeof one !== "string" && one.apps.includes(id)))
    return place < 0 ? order.length : place
}

// `id` moved to stand before `before`, or last if that is "".
function moved(order, id, before) {
    const result = copied(order)
    if (id === before) {
        return result
    }
    const one = takeFrom(result, id)
    if (one !== undefined) {
        result.splice(placeOf(result, before), 0, one)
    }
    return result
}

// Program `id` put into the folder `target`, or into a new one made with the
// program `target`.
function gathered(order, id, target, name) {
    const result = copied(order)
    if (id === target || typeof result.find(one => idOf(one) === id) === "object") {
        return result
    }
    takeFrom(result, id)
    const place = result.findIndex(one => idOf(one) === target)
    if (place < 0) {
        return copied(order)
    }
    if (typeof result[place] === "string") {
        const taken = new Set(result.map(idOf))
        let number = 1
        while (taken.has("folder-" + number)) {
            number += 1
        }
        result[place] = { folder: "folder-" + number, name: name, apps: [target, id] }
    } else {
        result[place].apps.push(id)
    }
    return result
}

function renamed(order, folder, name) {
    const result = copied(order)
    const one = result.find(one => idOf(one) === folder)
    if (one !== undefined && name.trim() !== "") {
        one.name = name.trim()
    }
    return result
}

// `id` taken out of its folder, to stand right after it.
function takenOut(order, id) {
    const result = copied(order)
    const place = placeOf(result, id)
    if (place === result.length || typeof result[place] === "string") {
        return result
    }
    takeFrom(result, id)
    result.splice(place + 1, 0, id)
    return result
}

// `id` moved inside its folder to stand before `before`, or last if "".
function movedWithin(order, id, before) {
    const result = copied(order)
    const one = result[placeOf(result, id)]
    if (id === before || one === undefined || typeof one === "string") {
        return result
    }
    one.apps.splice(one.apps.indexOf(id), 1)
    const place = one.apps.indexOf(before)
    one.apps.splice(place < 0 ? one.apps.length : place, 0, id)
    return result
}
