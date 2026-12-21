from helpers import ToolRunner, make_context


def test_level_actors_filters_and_counts():
    ctx, _ = make_context()
    runner = ToolRunner(ctx)
    out = runner.ok("level_actors", folder="Env")
    assert out.startswith("TestMap: 2 matched, 2 returned")
    assert "by class:" in out and "- Floor (StaticMeshActor) [Env] tags[Ground] @(0.0,0.0,0.0)" in out
    only_scatter = runner.ok("level_actors", **{"class": "Scatter"})
    assert "1 matched" in only_scatter and "Rocks" in only_scatter and "Floor" not in only_scatter


def test_inspect_actor_lists_components_compactly():
    ctx, _ = make_context()
    runner = ToolRunner(ctx)
    out = runner.ok("inspect_actor", actor="Rocks")
    assert "Rocks (ScatterActor)" in out
    assert "mesh=SM_Rock.SM_Rock materials=M_Rock.M_Rock instances=3" in out
    runner.fail("inspect_actor", actor="Nope")


def test_landscape_sample_reports_hits_and_misses():
    ctx, _ = make_context()
    runner = ToolRunner(ctx)
    out = runner.ok("landscape_sample", points=[[0, 0], [5000, 0]])
    assert "TestMap: 2 points" in out
    assert "- (0, 0) z=0 slope=0.0 deg on Floor" in out
    assert "- (5000, 0) nothing below" in out


def test_set_property_through_plugin_raw():
    ctx, plugin = make_context()
    runner = ToolRunner(ctx)
    path, bp = next((p, b) for p, b in plugin.project.items() if any(g["nodes"] for g in b["graphs"].values()))
    guid = next(iter(next(g for g in bp["graphs"].values() if g["nodes"])["nodes"]))
    out = runner.ok("plugin_raw", cmd="graph.set_property", params={"asset": path, "node": guid, "properties": {"Node.Sequence": "/Game/A.A"}})
    assert '"set":["Node.Sequence"]' in out
    assert plugin.calls[-1][0] == "graph.set_property"
