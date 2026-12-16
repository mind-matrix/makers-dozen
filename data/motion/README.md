# Motion sources

Each `sources/<id>.source.json` describes one motion capture source for `md motion prepare`: where its takes come
from, the licence they are under and the attribution it asks for, how to read them, and its bone map onto the
canonical Anny skeleton. `docs/design/motion-data.md` describes the format and the pipeline.

No motion capture data is kept in this repository. Download each source from its own site and point
`md motion prepare` at the files. CMU's terms let anyone use the data, commercially too, but forbid reselling it even
in converted form, so neither raw nor converted CMU data is ever committed or shipped.

| Source | File | Licence | Bone map |
|---|---|---|---|
| CMU Graphics Lab Motion Capture Database | `sources/cmu.source.json` | CMU's terms: any use, no resale of the data | Written from CMU's published ASF joint names; not yet checked against a downloaded take |
| 100STYLE | not yet written | CC BY 4.0 | Needs a 100STYLE BVH file: run `md motion bones` on one and map its joints |
| ACCAD | not yet written | CC BY 3.0 | Needs an ACCAD file taken from ACCAD itself, not AMASS's non-commercial copies |
