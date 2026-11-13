"""Read-only check of exported V2 CAD. Does not import or execute build_cad.py."""
from pathlib import Path
import itertools
import json
import math
import cadquery as cq
import vtk

ROOT = Path(__file__).resolve().parent
manifest = json.loads((ROOT/'cad_manifest.json').read_text(encoding='utf-8'))
printed = {n:m for n,m in manifest['parts'].items() if m['kind']=='printed'}
report = {'revision':manifest['revision'], 'parts':[], 'printed_collisions':[]}
shapes = {}

def edge_count(mesh, boundary=False, nonmanifold=False):
    edges=vtk.vtkFeatureEdges()
    edges.SetInputData(mesh)
    edges.BoundaryEdgesOff(); edges.NonManifoldEdgesOff()
    edges.FeatureEdgesOff(); edges.ManifoldEdgesOff()
    if boundary: edges.BoundaryEdgesOn()
    if nonmanifold: edges.NonManifoldEdgesOn()
    edges.Update()
    return edges.GetOutput().GetNumberOfCells()

for name,meta in printed.items():
    step=cq.importers.importStep(str(ROOT/f'{name}.step')).val()
    shapes[name]=step
    bb=step.BoundingBox()
    sb=[bb.xmin,bb.xmax,bb.ymin,bb.ymax,bb.zmin,bb.zmax]
    reader=vtk.vtkSTLReader()
    reader.SetFileName(str(ROOT/f'{name}_review.stl'))
    reader.MergingOn(); reader.Update()
    mesh=reader.GetOutput()
    mb=list(mesh.GetBounds())
    connectivity=vtk.vtkPolyDataConnectivityFilter()
    connectivity.SetInputData(mesh)
    connectivity.SetExtractionModeToAllRegions()
    connectivity.Update()
    degenerate=0
    for i in range(mesh.GetNumberOfCells()):
        cell=mesh.GetCell(i)
        if cell.GetNumberOfPoints()!=3:
            degenerate+=1
            continue
        a,b,c=(mesh.GetPoint(cell.GetPointId(j)) for j in range(3))
        u=[b[j]-a[j] for j in range(3)]
        v=[c[j]-a[j] for j in range(3)]
        cross=[u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]]
        if sum(x*x for x in cross)<1e-20:degenerate+=1
    entry={
      'name':name, 'step_valid':step.isValid(), 'step_solids':len(step.Solids()),
      'step_manifest_bounds_max_error':max(abs(a-b) for a,b in zip(sb,meta['bounds'])),
      'step_manifest_volume_error':abs(step.Volume()-meta['volume_mm3']),
      'stl_boundary_edges':edge_count(mesh,boundary=True),
      'stl_nonmanifold_edges':edge_count(mesh,nonmanifold=True),
      'stl_connected_regions':connectivity.GetNumberOfExtractedRegions(),
      'stl_degenerate_cells':degenerate,
      'stl_manifest_bounds_max_error':max(abs(a-b) for a,b in zip(mb,meta['bounds'])),
      'dimensions_mm':[sb[1]-sb[0],sb[3]-sb[2],sb[5]-sb[4]],
      'files_modified_utc_epoch':[(ROOT/f'{name}{suffix}').stat().st_mtime for suffix in ('.step','_review.stl')]
    }
    entry['pass']=entry['step_valid'] and entry['step_solids']==1 and entry['stl_boundary_edges']==0 and entry['stl_nonmanifold_edges']==0 and entry['stl_degenerate_cells']==0 and entry['stl_connected_regions']==1 and entry['step_manifest_bounds_max_error']<1e-4 and entry['stl_manifest_bounds_max_error']<1e-3 and entry['step_manifest_volume_error']<.01
    report['parts'].append(entry)

for scope in ('main','motor'):
    for a,b in itertools.combinations([n for n in printed if printed[n]['scope']==scope],2):
        vol=shapes[a].intersect(shapes[b]).Volume()
        report['printed_collisions'].append({'a':a,'b':b,'intersection_mm3':vol,'pass':vol<1e-5})

report['manifest_declared_collision_failures']=[c for c in manifest['collision_checks'] if not c['pass']]
report['geometry_summary']=manifest['geometry_summary']
report['pass']=len(printed)==7 and all(p['pass'] for p in report['parts']) and all(c['pass'] for c in report['printed_collisions']) and not report['manifest_declared_collision_failures']
print(json.dumps(report,ensure_ascii=False,indent=2))

