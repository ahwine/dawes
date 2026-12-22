# Optional: Zunder v0.6.0 Clipboard Optimization Patch

`zunder-v0.6.0-clipboard-opt.patch` applies local responsiveness improvements on top of Zunder `v0.6.0`:

- In-memory `cliphist list` caching (invalidated on reload/copy) and ranked UI capping (top 50 rows) for instant typing even with 700+ clipboard entries.
- Async debounced clipboard text/image preview rendering and multi-file drag support.
- Tiered app search ranking (direct name prefix/word matches always beat metadata/keyword hits, ordered by launch frequency).
- Disabled automatic update checks and changelog entries in the launcher.

Apply against upstream Zunder `v0.6.0`:

```bash
git apply zunder-v0.6.0-clipboard-opt.patch
```
