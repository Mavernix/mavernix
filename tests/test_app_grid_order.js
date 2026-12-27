// The application grid's order and folders (src/shell/AppGridOrder.js).
// Run by: node test_app_grid_order.js PATH_TO_THE_FILE

const assert = require("assert")
const fs = require("fs")
const vm = require("vm")

const context = vm.createContext({})
vm.runInContext(fs.readFileSync(process.argv[2], "utf8").replace(".pragma library", ""), context)
const same = (found, wanted) => assert.deepStrictEqual(JSON.parse(JSON.stringify(found)), wanted)
const games = { folder: "folder-1", name: "Games", apps: ["chess", "go"] }

// New programs come last; doubles, empty folders and nonsense go.
same(context.complete(undefined, ["a", "b"]), ["a", "b"])
same(context.complete(["b", "gone", "b", games, 7, null, { folder: "x", apps: ["go"] }], ["a", "b", "chess"]),
     ["b", "gone", games, "a"])

// Shown: what is not installed is left out, a folder of one is its program.
const entries = { a: "A", chess: "CHESS", go: "GO" }
same(context.shown(["a", "gone", games], entries, true),
     [{ id: "a", entry: "A" }, { id: "folder-1", name: "Games", entries: ["CHESS", "GO"] }])
same(context.shown([games], { go: "GO" }, true), [{ id: "go", entry: "GO" }])
same(context.shown([games], entries, false), [{ id: "chess", entry: "CHESS" }, { id: "go", entry: "GO" }])

same(context.moved(["a", "b", "c"], "c", "a"), ["c", "a", "b"])
same(context.moved(["a", "b", "c"], "a", ""), ["b", "c", "a"])
same(context.moved(["a", games], "folder-1", "a"), [games, "a"])
// Beside a program inside a folder (folders switched off): before the folder.
same(context.moved([games, "a"], "a", "go"), ["a", games])

same(context.gathered(["a", "b", "c"], "a", "c", "Two"), ["b", { folder: "folder-1", name: "Two", apps: ["c", "a"] }])
same(context.gathered(["a", games], "a", "folder-1", ""), [{ ...games, apps: ["chess", "go", "a"] }])
same(context.gathered([games, "a", "b"], "a", "b", "New")[1], { folder: "folder-2", name: "New", apps: ["b", "a"] })
// A folder does not go into another.
same(context.gathered([games, "a"], "folder-1", "a", ""), [games, "a"])

same(context.takenOut([games, "a"], "go"), ["chess", "go", "a"])
same(context.takenOut([{ ...games, apps: ["chess", "go", "b"] }, "a"], "go"),
     [{ ...games, apps: ["chess", "b"] }, "go", "a"])
same(context.takenOut(["a"], "a"), ["a"])
same(context.movedWithin([games], "go", "chess"), [{ ...games, apps: ["go", "chess"] }])
same(context.movedWithin([games], "chess", ""), [{ ...games, apps: ["go", "chess"] }])
same(context.renamed([games], "folder-1", " Play "), [{ ...games, name: "Play" }])
same(context.renamed([games], "folder-1", " "), [games])

// Nothing given was changed.
same(games, { folder: "folder-1", name: "Games", apps: ["chess", "go"] })
