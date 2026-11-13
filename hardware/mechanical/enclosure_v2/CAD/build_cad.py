"""GaitSense V2, millimetres. Explicit connector / routing envelopes, not fit proof.

Z is outward toward the display; retain the complete course development board.
Connector samples support conservative assumptions, not a universal Dupont/USB size.
"""
from pathlib import Path
import json, math
import cadquery as cq

HERE=Path(__file__).resolve().parent
OUT=HERE.parent
CAD=OUT/'CAD'; CAD.mkdir(parents=True,exist_ok=True)
W,L,H=104.,96.,62.
FLOOR,WALL,SPLIT=2.5,2.,58.
MCU_X,MCU_Y,MCU_BOTTOM=-45.,-32.,6.5
MCU_TOP=8.10
IMU_X,IMU_Y=33.,-12.
LCD_X,LCD_Y=-10.,8.
LCD_BOARD_BOTTOM=54.85
LCD_BOARD_TOP=56.45
LCD_BOTTOM,LCD_TOP=56.85,59.5
AA_X,AA_Y=-7.395,8.
BUTTON_X,BUTTON_Y=-10.,-19.
CONNECTOR_H=17.5
ROUTE_BOTTOM=MCU_TOP+CONNECTOR_H
ROUTE_TOP=LCD_BOARD_BOTTOM-CONNECTOR_H
USB_Z=8.57343884
CORNERS=[(x,y) for x in (-45.,45.) for y in (-41.,41.)]
MCU_HOLES=[(MCU_X+x,MCU_Y+y) for x in (2.35,57.65) for y in (2.35,57.65)]
IMU_HOLES=[(IMU_X+x,IMU_Y+y) for x in (-10.16,10.16) for y in (-10.16,10.16)]
LCD_HOLES=[(LCD_X+x,LCD_Y+y) for x in (-25.4,25.4) for y in (-14.605,14.605)]
PARTS={}; META={}
def box(w,l,h,x=0,y=0,z=0):
    return cq.Workplane('XY').box(w,l,h,centered=(True,True,False)).translate((x,y,z))
def roundbox(w,l,h,r=1,x=0,y=0,z=0):
    p=box(w,l,h)
    if r: p=p.edges('|Z').fillet(r)
    return p.translate((x,y,z))
def cyl(d,h,x=0,y=0,z=0):
    return cq.Workplane('XY').circle(d/2).extrude(h).translate((x,y,z))
def ring(w,l,h,t,r,x=0,y=0,z=0):
    return roundbox(w,l,h,r,x,y,z).cut(roundbox(w-2*t,l-2*t,h+2,max(.1,r-t),x,y,z-1))
def add(name,shape,color,kind='printed',label='',scope='main'):
    obj=shape.val() if isinstance(shape,cq.Workplane) else shape
    b=obj.BoundingBox();PARTS[name]=obj
    META[name]={'kind':kind,'scope':scope,'color':color,'label':label or name,
      'bounds':[b.xmin,b.xmax,b.ymin,b.ymax,b.zmin,b.zmax],
      'valid':obj.isValid(),'solids':len(obj.Solids()),'volume_mm3':obj.Volume()}
    return obj
def envelope(name,shape,label,routing=False,scope='main'):
    return add(name,shape,'#31adbc' if routing else '#eba449',
      'routing_envelope' if routing else 'connector_envelope',label,scope)

base=roundbox(W,L,SPLIT,6).cut(roundbox(W-4,L-4,SPLIT+2,4,z=FLOOR))
for side in (-1,1):
    for yy in (-25,25):
        ear=roundbox(11,28,4.5,3,side*55.5,yy)
        base=base.union(ear.cut(roundbox(3.4,22,6,1.1,side*57.5,yy,-.5)))
for x,y in CORNERS:
    base=base.union(cyl(8,SPLIT-FLOOR,x,y,FLOOR)).cut(cyl(2.5,13,x,y,SPLIT-12))
for x,y in MCU_HOLES:
    base=base.union(cyl(5.5,MCU_BOTTOM-FLOOR,x,y,FLOOR)).cut(cyl(2.1,5.5,x,y,2))
for x,y in IMU_HOLES:
    base=base.union(cyl(5.6,MCU_BOTTOM-FLOOR,x,y,FLOOR)).cut(cyl(2.1,5.5,x,y,2))
# USB opening bottom is 2.8, above the 2.5 mm floor. It is intentionally NOT
# centered on the USB mating center: this preserves a continuous bottom skin.
base=base.cut(roundbox(20,12,14,1,x=-15,y=47,z=2.8))
# Split exits and removable padded clamps, clear of the moved button cassette.
for xx in (-4,31):
    base=base.cut(box(12,8,6,xx,-47,52))
    base=base.union(roundbox(12,7,52-FLOOR,1,xx,-42,FLOOR))
    base=base.union(box(20,3,52-FLOOR,xx,-45,FLOOR))
    for dx in (-7.5,7.5):
        base=base.union(cyl(4.8,52-FLOOR,xx+dx,-42,FLOOR))
        base=base.cut(cyl(1.7,7,xx+dx,-42,46))
    clamp=roundbox(20,7,7,1.2,xx,-42,52).cut(box(7,9,6.1,xx,-42,51.9))
    for dx in (-7.5,7.5):clamp=clamp.cut(cyl(2.2,9,xx+dx,-42,51))
    add(f'cable_clamp_{xx}',clamp,'#8997a1',label='Removable cable clamp')
    add(f'clamp_lower_pad_{xx}',box(7,7,.5,xx,-42,52),'#dc899e','soft_reference','0.5 mm soft pad; measure before use')
    add(f'clamp_upper_pad_{xx}',box(7,7,.5,xx,-42,57.5),'#dc899e','soft_reference','0.5 mm soft pad; measure before use')
add('base',base,'#536d7c',label='V2 base enclosure')

lid=roundbox(W,L,H-SPLIT,6,z=SPLIT).cut(roundbox(W-4,L-4,2.01,4,z=SPLIT-.01))
lip=ring(99.4,91.4,4,1.5,3.7,z=SPLIT-2)
for x,y in CORNERS:lip=lip.cut(cyl(8.6,4,x,y,SPLIT-3))
lid=lid.union(lip)
for x,y in CORNERS:
    lid=lid.union(cyl(8,2,x,y,SPLIT)).cut(cyl(3.3,7,x,y,SPLIT-2))
    lid=lid.cut(cq.Solid.makeCone(1.65,3.25,1.6,cq.Vector(x,y,H-1.6)))
window=cq.Workplane('XY').workplane(offset=59.9).center(AA_X,AA_Y).rect(37.04,30.03).workplane(offset=2.2).rect(40.34,33.33).loft()
lid=lid.cut(window)
for x,y in LCD_HOLES:
    lid=lid.union(cyl(3.8,60-LCD_BOARD_TOP,x,y,LCD_BOARD_TOP))
    lid=lid.cut(cyl(1.7,4.8,x,y,LCD_BOARD_TOP-.25))
lid=lid.cut(roundbox(48.6,16.6,4,2.3,BUTTON_X,BUTTON_Y,60))
lid=lid.cut(roundbox(44.4,12.4,5,1.2,BUTTON_X,BUTTON_Y,58))
lid=lid.union(ring(50.4,18.4,1,3,2.5,BUTTON_X,BUTTON_Y,59))
for dx in (-21,21):
    lid=lid.union(cyl(5.5,4,BUTTON_X+dx,BUTTON_Y,56)).cut(cyl(2.1,5,BUTTON_X+dx,BUTTON_Y,55.5))
plate=roundbox(48,16,2,2,BUTTON_X,BUTTON_Y,60)
for dx in (-21,21):
    plate=plate.cut(cyl(2.7,4,BUTTON_X+dx,BUTTON_Y,59))
    plate=plate.cut(cq.Solid.makeCone(1.35,2.65,1.3,cq.Vector(BUTTON_X+dx,BUTTON_Y,60.7)))
# Local relief in the inward locating lip for each tall clamp and cable.
for xx in (-4,31):lid=lid.cut(box(22,12,4.1,xx,-44,55.9))
add('lid',lid,'#d5e0e7',label='V2 display lid')
add('button_blank',plate,'#a8bac4',label='Button panel shifted 7 mm toward USB')

step=HERE/'XMINI_Rev4_official.step'
mcu=cq.importers.importStep(str(step)).val().translate((MCU_X,MCU_Y,MCU_BOTTOM+.79843884))
add('controller_official',mcu,'#3c8a68','official_component','Official development-board STEP model')
imu=box(25.4,25.4,1.6,IMU_X,IMU_Y,6.5)
for x,y in IMU_HOLES:imu=imu.cut(cyl(3.048,3,x,y,6))
add('imu_pcb',imu,'#a64d55','reference_component','LSM6DSO board')
add('imu_chip',box(3,2.5,.9,IMU_X,IMU_Y,8.1),'#273640','reference_component','IMU chip outline')
for dy in (-7.62,7.5946):add(f'imu_qwiic_{dy}',box(5.2,3.2,3,IMU_X,IMU_Y+dy,8.1),'#ddd9c7','reference_component','Assumed Qwiic connector outline')
tft=box(55.88,34.29,1.6,LCD_X,LCD_Y,LCD_BOARD_BOTTOM)
for x,y in LCD_HOLES:tft=tft.cut(cyl(2.2,3,x,y,LCD_BOARD_BOTTOM-.5))
add('tft_pcb',tft,'#246785','reference_component','TFT PCB')
add('tft_lcd',box(45.83,34,2.65,LCD_X,LCD_Y,LCD_BOTTOM),'#293c47','reference_component','LCD module outline')
add('active_area',box(35.04,28.03,.04,AA_X,AA_Y,LCD_TOP),'#5c9ba7','reference_component','Active display area')
envelope('mcu_connector_envelope',box(59,59,CONNECTOR_H,-15,-2,MCU_TOP),
         'M2 measurement: board headers and sockets face the display; 17.5 mm height allowance')
envelope('tft_connector_envelope',box(5.5,25.7,CONNECTOR_H,LCD_X-25.4,LCD_Y,ROUTE_TOP),
         'M3 measurement: 10-pin socket, 25.7 mm long including sample tolerance, 17.5 mm deep')
# The 10-pin row is close to the mounting holes. Use a specified small-head M2
# candidate, NOT a generic pan head: NBK SNSS-M2-5-SD, head 3.0 +/-0.1, K=2.
# A 3.2 head keep-out leaves only 0.155 to the connector envelope; test physically.
for i,(x,y) in enumerate(LCD_HOLES):
    screw=cyl(3,2,x,y,LCD_BOARD_BOTTOM-2).union(cyl(2,5,x,y,LCD_BOARD_BOTTOM))
    add(f'tft_M2_small_head_{i}',screw,'#67727a','fastener_reference','Small-head M2 x 5 screw; 3 mm head diameter; threads omitted')
    envelope(f'tft_head_keepout_{i}',cyl(3.2,2.2,x,y,LCD_BOARD_BOTTOM-2.2),
             'M3 measurement: 3.2 mm head keep-out for the small-head M2 screw; excludes standard M2 heads')
envelope('shared_wire_layer',box(88,67,ROUTE_TOP-ROUTE_BOTTOM,0,-1.5,ROUTE_BOTTOM),
         'M4 measurement: shared wiring layer, 11.75 mm high; not assumed fully occupied',True)
envelope('lid_service_loop_zone',box(28,20,8,31,22,27),
         'M4 measurement: 28 x 20 x 8 mm lid service-loop zone; target extra wire length 10-15 mm, not yet fitted',True)
envelope('service_envelope',box(25,20,16,33,24,7),'M4 measurement: 25 x 20 x 16 mm insulated wiring space for driver and voltage divider')
envelope('button_envelope',box(38,10,10,BUTTON_X,BUTTON_Y,49),'38 x 10 x 10 mm button mechanism; model to be selected')
for dy in (-18,18):envelope(f'qwiic_envelope_{dy}',box(8,8,6,IMU_X,IMU_Y+dy,8),'Qwiic plug allowance; measure before use')
# Typical jumper: explicit 1.2 OD centerline bend example, engineering R8.
# It is a generic routing example, not a pin-to-pin electrical net.
path=(cq.Workplane('XZ').moveTo(-30,26.8).lineTo(-30,27.0)
      .threePointArc((-27.656854,32.656854),(-22,35.0)).lineTo(-8,35.0))
wire=cq.Workplane('XY',origin=(-30,-2,26.8)).circle(.6).sweep(path.translate((0,-2,0)))
add('single_wire_R8_example',wire,'#7758a6','wire_reference','1.2 mm wire diameter; R8 bend example, not an electrical net')
# Front risers show controlled clearance, kept behind the moved button cassette.
# Real bundle paths, tying slack and split-to-individual transitions remain TBD.
for xx in (-4,31):
    envelope(f'front_riser_{xx}',box(7,10,23,xx,-33,30),'M4 measurement: cable-exit bend space',True)
    # swept OD5 bundle: vertical rise and R8 turn to the exit at z55.
    path=(cq.Workplane('YZ').moveTo(-32,38).lineTo(-32,47)
          .threePointArc((-34.343146,52.656854),(-40,55)).lineTo(-51,55))
    bundle=cq.Workplane('XY',origin=(xx,-32,38)).circle(2.5).sweep(path.translate((xx,0,0)))
    add(f'exit_bundle_{xx}',bundle,'#7758a6','wire_reference','M4 measurement: 5 mm cable bundle with an R8 bend example')

# USB rubber/plastic overmould envelope reaches the metal mouth plane; no assumed
# insertion stop is used to evade the shell. Metal-plug mating geometry is omitted.
envelope('usb_overmould',roundbox(14,30,10,1.5,-15,44.075+15,USB_Z-5),
         'M1 measurement: conservative 14 x 10 x 30 mm USB overmould envelope')
envelope('usb_insertion_clearance',box(16,16,11,-15,47,USB_Z-5.5),
         'USB insertion clearance: 16 mm wide x 11 mm high; not a physical part',True)
usbwire=cq.Workplane('XZ').workplane(offset=-74.075).center(-15,USB_Z).circle(2.25).extrude(-14)
add('usb_cable_reference',usbwire,'#7758a6','wire_reference','4.5 mm USB cable diameter allowance; measure before use')

# Motor V2: keep both unknown .15/.30 factory layers as conservative placeholders.
# They might include a removable liner; physical identification is required.
mb=roundbox(34,24,5.8,3)
for xx in (-12.5,12.5):mb=mb.cut(roundbox(3.4,20.5,7,1,xx,0,-.5))
mb=mb.cut(cyl(10.8,7,z=1.0)).cut(box(5,14,3.5,0,8,2.0))
for xx in (-8,8):mb=mb.cut(cyl(1.7,6.5,xx,0,.3))
mc=roundbox(21,14,1.2,3,z=5.8).cut(cyl(8.8,3,z=5.3))
for xx in (-8,8):mc=mc.cut(cyl(2.2,3,xx,0,5.3))
mc=mc.cut(box(5,7,2,0,6,5.6))
add('motor_base',mb,'#536d7c',label='Motor base with a continuous adhesive mounting surface',scope='motor')
add('motor_cap',mc,'#d5e0e7',label='Retaining cap; nominally clear of the motor',scope='motor')
add('motor_adhesive',cyl(9.5,.5,z=1),'#dc899e','soft_reference','M5 measurement: added 0.50 mm adhesive layer',scope='motor')
add('motor_lower_unknown_layer',cyl(10,.15,z=1.5),'#ac83ba','soft_reference','M5: 0.15 mm layer from the source drawing; identify material and whether to retain it',scope='motor')
add('motor_reference',cyl(10,2.7,z=1.65),'#b1b9be','reference_component','Motor body, 2.70 mm thick',scope='motor')
add('motor_upper_unknown_layer',cyl(10,.3,z=4.35),'#ac83ba','soft_reference','M5: 0.30 mm layer from the source drawing; identify material and whether to retain it',scope='motor')
envelope('motor_stack_allowance',cyl(10.4,4.2,z=1),'M5 measurement: 4.20 mm total stack allowance including adhesive; not a manufacturer-guaranteed maximum',scope='motor')

# Export ordinary assembly and a second assembly WITH all reserve volumes.
for name,obj in PARTS.items():
    if META[name]['kind']=='printed':
        assert obj.isValid() and len(obj.Solids())==1,name
        cq.exporters.export(obj,str(CAD/f'{name}.step'))
        cq.exporters.export(obj,str(CAD/f'{name}_review.stl'),tolerance=.06,angularTolerance=.15)
for scope in ('main','motor'):
    for keep_envelopes in (False,True):
        ass=cq.Assembly(name=f'GaitSense_V2_{scope}')
        for name,obj in PARTS.items():
            m=META[name]
            if m['scope']!=scope:continue
            if not keep_envelopes and m['kind'].endswith('_envelope'):continue
            c=m['color'].lstrip('#');rgb=tuple(int(c[i:i+2],16)/255 for i in (0,2,4))
            ass.add(obj,name=name,color=cq.Color(*rgb,.32 if m['kind'].endswith('_envelope') else 1))
        suffix='with_clearances' if keep_envelopes else 'assembly'
        ass.export(str(CAD/f'GaitSense_V2_{scope}_{suffix}.step'))
checks=[]
def check(a,b):
    vol=PARTS[a].intersect(PARTS[b]).Volume()
    checks.append({'a':a,'b':b,'intersection_mm3':vol,'pass':vol<.01})
for a,b in [('base','lid'),('base','controller_official'),('base','imu_pcb'),
 ('lid','tft_pcb'),('lid','tft_lcd'),('lid','button_blank'),
 ('base','usb_overmould'),('lid','usb_overmould'),('base','usb_insertion_clearance'),
 ('mcu_connector_envelope','tft_connector_envelope'),
 ('button_envelope','tft_pcb'),('button_envelope','tft_lcd'),
 ('motor_base','motor_reference'),('motor_cap','motor_reference'),
 ('motor_base','motor_adhesive'),('motor_cap','motor_stack_allowance')]:check(a,b)
for name in ('mcu_connector_envelope','tft_connector_envelope','shared_wire_layer',
             'service_envelope','front_riser_-4','front_riser_31','single_wire_R8_example',
             'exit_bundle_-4','exit_bundle_31'):
    for other in ('base','lid','button_blank','tft_pcb','tft_lcd'):
        check(name,other)
for xx in (-4,31):
    check(f'exit_bundle_{xx}',f'cable_clamp_{xx}')
    check(f'cable_clamp_{xx}','lid')
    check(f'exit_bundle_{xx}','button_envelope')
for i in range(4):check(f'tft_head_keepout_{i}','tft_connector_envelope')
for other in ('base','lid','service_envelope','button_envelope','tft_pcb','tft_lcd'):
    check('lid_service_loop_zone',other)

manifest={'revision':'V2 REVIEW - 2026-11-11','units':'mm','body':[W,L,H],
 'with_strap_ears':[122,L,H],'wall':WALL,'floor':FLOOR,'split_z':SPLIT,
 'parts':META,'collision_checks':checks,
 'geometry_summary':{'pcb_top_mcu':MCU_TOP,'mcu_connectors_top':ROUTE_BOTTOM,
   'screen_pcb_back':LCD_BOARD_BOTTOM,'screen_connectors_bottom':ROUTE_TOP,
   'shared_wire_layer_height':ROUTE_TOP-ROUTE_BOTTOM,'connector_allowance_height':CONNECTOR_H,
   'usb_opening':[20,14],'usb_opening_bottom':2.8,'usb_mating_center_z':USB_Z,
   'usb_mould_envelope_WHL':[14,10,30],'usb_mouth_y':44.075,
   'wire_diameter_example':1.2,'bundle_diameter_assumed':5,'bend_radius_assumed':8,
   'service_loop_zone':[28,20,8],'target_service_slack_extra_length':[10,15],
   'tft_connector_length_envelope':25.7,'tft_small_screw_candidate':'NBK SNSS-M2-5-SD',
   'tft_screw_head_nominal_diameter':3.0,'tft_screw_head_max_reference':3.1,
   'tft_screw_head_keepout_diameter':3.2,'tft_head_to_connector_nominal_keepout_gap':.155,
   'motor_body_thickness':2.7,'motor_adhesive_nominal':.5,'motor_stack_nominal':3.65,
   'motor_unknown_lower_layer':.15,'motor_unknown_upper_layer':.3,
   'motor_stack_allowance':4.2,'motor_cavity_height':4.8,'motor_pod_height':7.0,
   'motor_floor':1.0,'motor_base_height':5.8,'motor_cap_thickness':1.2,
   'motor_nominal_top_gap':1.15,'motor_allowance_top_gap':.6},
 'measurement_tags':{
   'M1':'Measure the actual Micro-B overmould width, height and length, metal projection, shoulder position when fully inserted, and cable diameter.',
   'M2':'Confirm the board model and header orientation; measure the mated socket height and wire exit.',
   'M3':'Confirm the display version and 10-pin socket length, position and mated height. Check clearance to the 3 mm small-head M2 screw; the 3.2 mm keep-out has only 0.155 mm nominal clearance.',
   'M4':'Measure wire count, bundle diameter, bend and lid-removal slack, and compressed clamp-pad thickness.',
   'M5':'Measure the motor body and adhesive/insulation stack, adhesive compression, and lead/solder protrusions.'},
 'limits':['HRS-07/08 deferred by user','no added perfboard',
   'complete course controller retained; headers assumed toward display, not board underside',
   'connector and routing envelopes can intentionally overlap components or shared service space',
   'wire traces are geometry examples, not validated pin-to-pin wiring',
   'M2 screw cylinders intentionally enter 1.7 pilot zones; threads omitted and must be formed/tested',
   'tft screws require the specified small head; ordinary M2 pan heads are NOT covered',
   'R8 applies to internal wire/bundle examples, not a manufacturer minimum or USB bend guarantee',
   'no physical fitting, print tolerance or screw verification completed']}
for p in (HERE/'cad_manifest.json',CAD/'cad_manifest.json'):
    p.write_text(json.dumps(manifest,ensure_ascii=False,indent=2),encoding='utf-8')
scene=[]
for name,obj in PARTS.items():
    obj.exportBrep(str(HERE/f'{name}.brep'))
    vv,ff=obj.tessellate(.1,.25)
    scene.append({'name':name,**META[name],
      'vertices':[[round(v.x,4),round(v.y,4),round(v.z,4)] for v in vv],'triangles':ff})
(HERE/'scene.json').write_text(json.dumps(scene,separators=(',',':')),encoding='utf-8')
failed=[c for c in checks if not c['pass']]
print(json.dumps({'parts':len(PARTS),'checks':len(checks),'failures':failed,'body':manifest['body']},ensure_ascii=False),flush=True)
