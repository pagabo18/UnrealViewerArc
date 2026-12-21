"""Read-only tools over the open level (added 2026-10-30 for CreatureRecon's world generator audit): actors with their
labels, tags, folders and transforms; one actor's components and instances; the ground under points."""
from . import P, schema, tool


def _fmt_transform(t):
    if not t:
        return ""
    loc = ",".join(t.get("location", []))
    rot = ",".join(t.get("rotation", []))
    scale = ",".join(t.get("scale", []))
    return f"@({loc}) rot({rot}) scale({scale})"


@tool("level_actors",
      "List the open level's actors (label, class, folder, tags, transform). Filters: class (substring), label (substring), "
      "tag (exact, e.g. CRGen.Section=towns), folder (prefix), box [minX,minY,maxX,maxY] in cm. Paged with limit/offset; "
      "byClass gives the counts of everything matched. Read-only.",
      schema({
          "class": P("string", "Substring of the class name (e.g. CRScatter, StaticMeshActor)."),
          "label": P("string", "Substring of the actor label."),
          "tag": P("string", "An exact actor tag."),
          "folder": P("string", "Outliner folder prefix."),
          "box": P("array", "[minX, minY, maxX, maxY] in cm; only actors whose location lies inside.", items={"type": "number"}),
          "limit": P("integer", "Rows to return (default 200, max 5000)."),
          "offset": P("integer", "Rows to skip."),
          "transforms": P("boolean", "Include transforms (default true)."),
      }))
def level_actors(ctx, **kwargs):
    params = {k: v for k, v in kwargs.items() if v is not None}
    result = ctx.client.call("level.actors", params)
    lines = [f"{result.get('level')}: {result.get('matched')} matched, {result.get('returned')} returned from offset {result.get('offset')}"]
    by_class = result.get("byClass") or {}
    if by_class:
        lines.append("by class: " + ", ".join(f"{k}={v}" for k, v in sorted(by_class.items(), key=lambda kv: -kv[1])[:25]))
    for row in result.get("actors", []):
        tags = ",".join(row.get("tags", []))
        folder = f" [{row['folder']}]" if row.get("folder") else ""
        lines.append(f"- {row.get('label')} ({row.get('class')}){folder} tags[{tags}] {_fmt_transform(row.get('transform'))}")
    return "\n".join(lines)


@tool("inspect_actor",
      "One actor of the open level by label or name: class, folder, tags, transform, attachments, and each component with "
      "its class, parent, mobility, mesh, materials and instance count (ISM/HISM). Read-only.",
      schema({"actor": P("string", "Actor label or object name.")}, ["actor"]))
def inspect_actor(ctx, actor):
    result = ctx.client.call("level.inspect_actor", {"actor": actor})
    lines = [f"{result.get('label')} ({result.get('class')}) folder[{result.get('folder')}] tags[{','.join(result.get('tags', []))}]",
             f"  {_fmt_transform(result.get('transform'))}",
             f"  attached to: {result.get('attachedTo') or '-'}; attached actors: {result.get('attachedActors')}; instances: {result.get('instances')}"]
    for c in result.get("components", []):
        extra = ""
        if c.get("mesh"):
            extra += f" mesh={c['mesh'].split('/')[-1]}"
        if c.get("materials"):
            extra += " materials=" + ",".join(m.split("/")[-1] for m in c["materials"])
        if "instances" in c:
            extra += f" instances={c['instances']}"
        lines.append(f"  - {c.get('name')} ({c.get('class')}) parent={c.get('parent') or '-'} {c.get('mobility', '')}{extra}")
    return "\n".join(lines)


@tool("landscape_sample",
      "The ground under points of the open level: a trace straight down per [x, y] (cm) gives z, slope in degrees and the "
      "actor and component hit (the landscape, a scatter, a floor). Read-only.",
      schema({
          "points": P("array", "[[x, y], ...] in cm.", items={"type": "array", "items": {"type": "number"}}),
          "top": P("number", "Trace start height (default 100000)."),
          "bottom": P("number", "Trace end height (default -100000)."),
      }, ["points"]))
def landscape_sample(ctx, points, top=None, bottom=None):
    params = {"points": points}
    if top is not None:
        params["top"] = top
    if bottom is not None:
        params["bottom"] = bottom
    result = ctx.client.call("level.ground", params)
    lines = [f"{result.get('level')}: {len(result.get('points', []))} points"]
    for p in result.get("points", []):
        if p.get("hit"):
            lines.append(f"- ({p['x']:.0f}, {p['y']:.0f}) z={p['z']:.0f} slope={p['slopeDeg']:.1f} deg on {p.get('actor')} ({p.get('component')})")
        else:
            lines.append(f"- ({p['x']:.0f}, {p['y']:.0f}) nothing below")
    return "\n".join(lines)
