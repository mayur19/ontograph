import { api, ApiError } from "./api.js";
import { renderObject, renderResults, renderSchema } from "./render.js";

const $ = <T extends HTMLElement>(id: string) => document.getElementById(id) as T;

const query = $<HTMLTextAreaElement>("query");
const status = $("status");
const errorBox = $("error");
const plan = $("plan");
const results = $("results");
const timing = $("timing");
const inspector = $("inspector");

const HISTORY_KEY = "ontograph.history";

function showError(e: unknown): void {
  errorBox.hidden = false;
  errorBox.textContent = e instanceof ApiError ? `${e.code}: ${e.message}` : String(e);
}

async function openObject(id: number): Promise<void> {
  try {
    const obj = await api.object(id);
    inspector.hidden = false;
    renderObject(inspector, obj, openObject);
  } catch (e) {
    showError(e);
  }
}

async function run(): Promise<void> {
  const text = query.value.trim();
  if (!text) return;
  errorBox.hidden = true;
  plan.hidden = true;
  timing.textContent = "running…";
  try {
    const res = await api.query(text);
    timing.textContent = `${res.rows.length.toLocaleString()} rows in ${res.elapsedMs.toFixed(1)} ms (snapshot ${res.snapshot})`;
    renderResults(results, res, openObject);
    const history: string[] = JSON.parse(localStorage.getItem(HISTORY_KEY) ?? "[]");
    localStorage.setItem(HISTORY_KEY, JSON.stringify([text, ...history.filter((h) => h !== text)].slice(0, 50)));
  } catch (e) {
    timing.textContent = "";
    showError(e);
  }
}

async function explain(): Promise<void> {
  errorBox.hidden = true;
  try {
    const res = await api.explain(query.value);
    plan.hidden = false;
    plan.textContent = res.plan;
  } catch (e) {
    showError(e);
  }
}

$("run").addEventListener("click", run);
$("explain").addEventListener("click", explain);
query.addEventListener("keydown", (ev) => {
  if (ev.key === "Enter" && (ev.ctrlKey || ev.metaKey)) {
    ev.preventDefault();
    void run();
  }
});

api
  .schema()
  .then((s) => {
    status.textContent = "connected";
    renderSchema($("schema"), s);
  })
  .catch((e) => {
    status.textContent = "server unavailable";
    status.classList.add("down");
    showError(e);
  });
