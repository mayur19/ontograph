// Client for the HTTP API served by `ontograph serve` (docs/SPEC.md §11).

export type Cell = null | boolean | number | string;

export interface QueryResult {
  columns: string[];
  rows: Cell[][];
  elapsedMs: number;
  snapshot: number;
}

export interface SchemaInfo {
  types: { name: string; count: number; properties: { name: string; kind: string }[] }[];
  links: { name: string; from: string; to: string }[];
}

export interface ObjectInfo {
  id: number;
  type: string;
  properties: Record<string, Cell>;
  links: { link: string; direction: "out" | "in"; count: number; sample: number[] }[];
}

export class ApiError extends Error {
  constructor(public code: string, message: string) {
    super(message);
  }
}

async function call<T>(path: string, init?: RequestInit): Promise<T> {
  let res: Response;
  try {
    res = await fetch(path, init);
  } catch {
    throw new ApiError("UNAVAILABLE", "The Ontograph server is not reachable. Start it with `ontograph serve --dir <store>`.");
  }
  const body = await res.json().catch(() => null);
  if (!res.ok) {
    const err = body?.error ?? { code: "HTTP_" + res.status, message: res.statusText };
    throw new ApiError(err.code, err.message);
  }
  return body as T;
}

export const api = {
  schema: () => call<SchemaInfo>("/api/schema"),
  query: (ogql: string) =>
    call<QueryResult>("/api/query", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ ogql }) }),
  explain: (ogql: string) =>
    call<{ plan: string }>("/api/explain", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ ogql }) }),
  object: (id: number) => call<ObjectInfo>(`/api/objects/${id}`),
};
