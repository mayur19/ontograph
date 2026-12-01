import type { Cell, ObjectInfo, QueryResult, SchemaInfo } from "./api.js";

function el<K extends keyof HTMLElementTagNameMap>(tag: K, text?: string, cls?: string): HTMLElementTagNameMap[K] {
  const e = document.createElement(tag);
  if (text !== undefined) e.textContent = text;
  if (cls) e.className = cls;
  return e;
}

// Columns produced by id(x) hold object ids; they become links to the
// inspector.
function isIdColumn(name: string): boolean {
  return /^id\([a-zA-Z_][a-zA-Z0-9_]*\)$/.test(name);
}

export function renderResults(target: HTMLElement, result: QueryResult, onObject: (id: number) => void): void {
  target.replaceChildren();
  const table = el("table");
  const head = el("tr");
  for (const c of result.columns) head.append(el("th", c));
  table.append(el("thead"), el("tbody"));
  table.tHead!.append(head);
  const idCols = result.columns.map(isIdColumn);
  for (const row of result.rows) {
    const tr = el("tr");
    row.forEach((cell: Cell, i: number) => {
      const td = el("td");
      if (cell === null) {
        td.textContent = "null";
        td.className = "null";
      } else if (idCols[i] && typeof cell === "number") {
        const a = el("a", String(cell), "obj");
        a.addEventListener("click", () => onObject(cell));
        td.append(a);
      } else {
        td.textContent = String(cell);
        if (typeof cell === "number") td.className = "num";
      }
      tr.append(td);
    });
    table.tBodies[0].append(tr);
  }
  target.append(table);
}

export function renderSchema(target: HTMLElement, schema: SchemaInfo): void {
  target.replaceChildren();
  for (const t of schema.types) {
    const box = el("div", undefined, "type");
    box.append(el("b", `${t.name} (${t.count.toLocaleString()})`));
    for (const p of t.properties) box.append(el("span", `${p.name}: ${p.kind}`));
    target.append(box);
  }
  const links = el("div", undefined, "type");
  links.append(el("b", "Links"));
  for (const l of schema.links) links.append(el("span", `${l.from} -${l.name}-> ${l.to}`));
  target.append(links);
}

export function renderObject(target: HTMLElement, obj: ObjectInfo, onObject: (id: number) => void): void {
  target.replaceChildren(el("h2", `${obj.type} ${obj.id}`));
  const dl = el("dl");
  for (const [k, v] of Object.entries(obj.properties)) dl.append(el("dt", k), el("dd", v === null ? "null" : String(v)));
  target.append(dl);
  for (const l of obj.links) {
    const head = el("p", `${l.direction === "out" ? "→" : "←"} ${l.link} (${l.count.toLocaleString()})`);
    target.append(head);
    for (const id of l.sample) {
      const a = el("a", String(id), "obj");
      a.addEventListener("click", () => onObject(id));
      target.append(a, document.createTextNode(" "));
    }
  }
}
