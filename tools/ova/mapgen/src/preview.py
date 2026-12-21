"""Layout preview drawn from generated coordinates, not a generic illustration."""
import html,json
from geometry import fmt

def write_preview(scene,outdir):
    md=scene.metadata;lo,hi=scene.bounds();pad=128
    view=(lo[0]-pad,-hi[1]-pad,hi[0]-lo[0]+pad*2,hi[1]-lo[1]+pad*2)
    elements=[]
    def poly(vertices,fill,stroke='#a4b4be',sw=3):
        pts=' '.join(fmt(x)+','+fmt(-y) for x,y,*_ in vertices)
        return '<polygon points="'+pts+'" fill="'+fill+'" stroke="'+stroke+'" stroke-width="'+str(sw)+'"/>'
    if scene.mode=='race':
        from race import Node,footprint
        pts=[Node(**n) for n in md['centerline']]
        modules={m['id']:m for m in md['sections']}
        # Draw the actual upward-facing deck, lip, island and shaft polygons.
        # An ideal centreline polygon would falsely fill the intentional gaps.
        colours={'floor':'#536873','platform':'#69878a','ramp':'#6f9298','checker':'#d4d4c2','landing':'#98bda7',
                 'hazard':'#794c3c','shaft':'#293c46','lip':'#efd3a4','pad_start':'#edc85e','pad_hyper':'#ef9640',
                 'pad_tactical':'#7fccaf','pad_lift':'#55cee8','portal':'#8bd8d9','impact':'#a78152','edge_seam':'#cdab66','bevel_metal':'#b1aea0'}
        faces=[]
        for brush in scene.brushes:
            for f in brush.faces:
                if f.normal[2]>.65 and f.material in colours:
                    xyz=[brush.vertices[j] for j in f.ids]
                    faces.append((sum(p[2] for p in xyz)/len(xyz),xyz,f.material))
        for height,xyz,mat in sorted(faces,key=lambda row:row[0]):
            elements.append(poly(xyz,colours[mat],colours[mat],.25))
        for device in md.get('race_devices',[]):
            arc=device.get('samples',[])
            if len(arc)>1:
                coords=' '.join(fmt(x)+','+fmt(-y) for x,y,z in arc)
                tone={'hyper':'#ffad50','lift':'#6bd8f6','tactical':'#92dec1','start':'#f1c873'}.get(device['kind'],'white')
                elements.append('<polyline fill="none" stroke="'+tone+'" stroke-width="8" stroke-dasharray="16 12" points="'+coords+'"/>')
        for label,color in [('start','#bfe2cd'),('finish','#e5bb64')]:
            p=Node(**md[label]);left,right=__import__('race').xy_at(p,-p.width/2),__import__('race').xy_at(p,p.width/2)
            elements.append('<line x1="%s" y1="%s" x2="%s" y2="%s" stroke="%s" stroke-width="40"/>'%(fmt(left[0]),fmt(-left[1]),fmt(right[0]),fmt(-right[1]),color))
        low=min(n.z for n in pts); high=max(max(n.z for n in pts),low+128)
        sy=lambda z:145-(z-low)*105/(high-low)
        groups=[[]]
        for j,n in enumerate(pts):
            if j and j-1 in md.get('discontinuity_after',[]): groups.append([])
            groups[-1].append(fmt(n.s/pts[-1].s*900)+','+fmt(sy(n.z)))
        elevation='<h2>Streckenhöhe</h2><p>Geplante Bezugshöhe; Unterbrechungen markieren Transfers. Begehbare Flächen und echte Lücken sind im Grundriss dargestellt.</p><svg viewBox="0 0 900 170" style="height:150px">'+''.join('<polyline points="'+' '.join(group)+'" fill="none" stroke="#aacee0" stroke-width="3"/>' for group in groups)+'</svg>'
        fields = ('nominal_width', 'turn45', 'turn90', 'hairpin180', 's_bends', 'climbs', 'descents',
                  'planning_attempts', 'actual_open_length_percent', 'curve_count', 'total_drop_u')
        stats = {key: md[key] for key in fields if key in md}
    else:
        for b in scene.brushes:
            if b.tag in ('merged ground floor','pit bottom'):
                f=max(b.faces,key=lambda f:f.normal[2]);elements.append(poly([b.vertices[i] for i in f.ids],'#4b6372' if b.tag=='merged ground floor' else '#823d36'))
        for b in scene.brushes:
            if b.tag in ('distributed cover','45-degree main arena corner','merged structural boundary'):
                f=max(b.faces,key=lambda f:f.normal[2]);elements.append(poly([b.vertices[i] for i in f.ids],'#b28a67'))
        # Upper structures are translucent; ground floor remains visible.
        for b in scene.brushes:
            if any(t in b.tag for t in ('gallery level','cross-arena bridge','stair landing','16-unit stair','walkable ramp')):
                f=max(b.faces,key=lambda f:f.normal[2]);elements.append('<g class="upper" opacity="0.62">'+poly([b.vertices[i] for i in f.ids],'#7ba99e','#bae6d9',2)+'</g>')
        elevation='<p><label><input type="checkbox" checked onchange="document.querySelectorAll(\'.upper\').forEach(e=>e.style.display=this.checked?\'\':\'none\')"> Obere Ebenen / Treppen anzeigen</label></p>'
        stats={k:md[k] for k in ['team_size','floors','actual_deathmatch_spawns','stair_flights','ramp_flights','cover_count','sampled_walk_nodes','sampled_component_sizes']}
    for x,y,z in scene.spawns:elements.append('<circle cx="'+fmt(x)+'" cy="'+fmt(-y)+'" r="16" fill="#e7db98"/>')
    svg='<svg xmlns="http://www.w3.org/2000/svg" viewBox="'+' '.join(fmt(x) for x in view)+'"><rect x="'+fmt(view[0])+'" y="'+fmt(view[1])+'" width="'+fmt(view[2])+'" height="'+fmt(view[3])+'" fill="#17242d"/>'+''.join(elements)+'</svg>'
    (outdir/'layout.svg').write_text(svg,encoding='utf-8')
    doc='''<!doctype html><html lang="de"><meta charset="utf-8"><title>OVA Layout</title><style>
body{background:#111b24;color:#e3e9ed;font:16px system-ui;margin:28px}h1{font-size:24px}svg{width:100%;max-height:760px}pre{white-space:pre-wrap;background:#21313d;padding:16px}small{color:#b6c5d0}</style>
<h1>'''+html.escape(scene.name)+'''</h1><small>Tatsaechlich generierte Geometrie. Draufsicht ist keine Ingame-Aufnahme. Licht und Spielgefuehl im OVA-Client pruefen.</small>'''+svg+elevation+'<h2>Gemessene Layoutdaten</h2><pre>'+html.escape(json.dumps(stats,indent=2,ensure_ascii=False))+'</pre></html>'
    (outdir/'VORSCHAU.html').write_text(doc,encoding='utf-8')
