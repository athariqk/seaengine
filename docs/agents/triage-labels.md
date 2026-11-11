# Triage labels

Role strings used in the `Status:` line of files under `.scratch/` (specs, issues, wayfinder
tickets). Keep the literal `Status:` prefix so grep and `/wayfinder` can find them.

## Status values

| Status | Meaning |
|---|---|
| `open` | Known, not started. Default for new issue files. |
| `claimed` | Work in progress. Set (and saved) before starting work so parallel agents skip it. |
| `blocked` | Waiting on another ticket; requires a `Blocked by: NN, NN` line. |
| `resolved` | Done. Append the outcome under an `## Answer` heading (issues) or update the spec body (specs). |
| `wontfix` | Deliberately not doing it. Put the reason next to the label. |
| `superseded` | Replaced by another ticket/spec/ADR; link the replacement. |

## Type values (issues)

| Type | Use for |
|---|---|
| `task` | A concrete change with a known shape. |
| `research` | Reading/investigation that ends in a written finding. |
| `prototype` | Throwaway implementation that answers a design question. |
| `grilling` | Stress-testing a plan or decision with the user. |

## Lifecycle

- One ticket per file: `.scratch/<effort>/issues/NN-<slug>.md`, numbered from `01`.
- Specs: `.scratch/<effort>/spec.md`.
- Archived specs (not live instructions): `.scratch/archive/<effort>/spec.md`.
- An issue is unblocked when every file listed in `Blocked by:` is `resolved`.
- When a spec/issue contradicts an ADR, surface it explicitly instead of silently overriding.
