"""Plasma CAM for flat parts lying on XY in the ACTIVE Fusion document (2026-11-30).

make(app, flat_component_prefix, job) builds one Manufacture setup (cutting), three 2D Profile operations with the
library tool "Crossfire-WhitneyDesignLabs", posts with FireControl-v1.6.cps and copies the .nc beside this file,
with a <job>.expected.json listing every loop and the box its torch path should cover. check_nc.py compares the two.

Rules learned on coupon v1 (materials/plasma.md):
  - zero = lower-left top corner of the stock; stock = parts + MARGIN all round;
  - inside cuts first (small ones, then big ones), outlines last, small parts before big ones;
  - inside loops are picked as chains and REVERSED: the API's default direction puts the torch on the wrong side;
  - nothing is trusted until the posted file has been read back.
The table itself is not driven from here: the operator loads the file in FireControl. Amps and air are set on the cutter.
"""
import adsk.core, adsk.fusion, adsk.cam, json, os, shutil, time

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = 'Crossfire-WhitneyDesignLabs'
POST = 'FireControl-v1.6.cps'
MARGIN = 5.0
SMALL_LIMIT = 8.0            # an inside loop narrower than this gets the short lead-in
LEAD_SMALL, LEAD_BIG, LEAD_OUT = 1.0, 4.0, 5.0


def _top_face(body):
    best = None
    for f in body.faces:
        ok, n = f.evaluator.getNormalAtPoint(f.pointOnFace)
        if ok and n.z > 0.99 and (best is None or f.pointOnFace.z > best.pointOnFace.z):
            best = f
    return best


def _tool():
    tl = adsk.cam.CAMManager.get().libraryManager.toolLibraries
    root = tl.urlByLocation(adsk.cam.LibraryLocations.LocalLibraryLocation)
    for a in tl.childAssetURLs(root):
        lib = tl.toolLibraryAtURL(a)
        for i in range(lib.count):
            d = json.loads(lib.item(i).toJson())
            if d.get('description') == TOOL:
                return lib.item(i), float(d['geometry']['CW'])
    raise RuntimeError('tool %s not in the local library' % TOOL)


def make(app, flat_prefix, job, feed=1800, flip=()):
    ui = app.userInterface
    doc = app.activeDocument
    des = adsk.fusion.Design.cast(doc.products.itemByProductType('DesignProductType'))
    root = des.rootComponent
    bodies = []
    for i in range(root.occurrences.count):
        occ = root.occurrences.item(i)
        if occ.component.name.startswith(flat_prefix):
            bodies = [occ.bRepBodies.item(k) for k in range(occ.bRepBodies.count)]
    if not bodies and flat_prefix == '':
        bodies = [root.bRepBodies.item(k) for k in range(root.bRepBodies.count)]
    assert bodies, 'no flat bodies found for prefix %r in %s' % (flat_prefix, doc.name)
    ui.workspaces.itemById('CAMEnvironment').activate()
    adsk.doEvents()
    cam = adsk.cam.CAM.cast(doc.products.itemByProductType('CAMProductType'))
    for i in range(cam.setups.count - 1, -1, -1):
        if cam.setups.item(i).name == job:
            cam.setups.item(i).deleteMe()
    for i in range(cam.ncPrograms.count - 1, -1, -1):
        if cam.ncPrograms.item(i).name == job:
            cam.ncPrograms.item(i).deleteMe()
    tool, kerf = _tool()
    si = cam.setups.createInput(adsk.cam.OperationTypes.JetOperation)
    si.name = job
    si.models = bodies
    si.parameters.itemByName('job_stockOffsetSides').expression = '%g mm' % MARGIN
    si.parameters.itemByName('job_stockOffsetTop').expression = '0 mm'
    setup = cam.setups.add(si)
    setup.parameters.itemByName('wcs_origin_boxPoint').expression = "'top 1'"
    o = setup.workCoordinateSystem.translation        # in mm here
    ox, oy = o.x, o.y

    small, big, outer, expected = [], [], [], []
    order = sorted(bodies, key=lambda b: b.volume)
    for b in order:
        f = _top_face(b)
        for lp in f.loops:
            bb = lp.boundingBox
            x0, x1, y0, y1 = bb.minPoint.x * 10 - ox, bb.maxPoint.x * 10 - ox, bb.minPoint.y * 10 - oy, bb.maxPoint.y * 10 - oy
            if lp.isOuter:
                outer.append((b, f))
                expected.append({'part': b.name, 'kind': 'outline', 'box': [x0 - kerf / 2, x1 + kerf / 2, y0 - kerf / 2, y1 + kerf / 2]})
            else:
                kind = 'small' if min(x1 - x0, y1 - y0) < SMALL_LIMIT else 'big'
                (small if kind == 'small' else big).append((x0, y0, lp))
                expected.append({'part': b.name, 'kind': 'inside-' + kind, 'drawn': [x1 - x0, y1 - y0],
                                 'box': [x0 + kerf / 2, x1 - kerf / 2, y0 + kerf / 2, y1 - kerf / 2]})
    small.sort(key=lambda s: (round(s[1] / 30), s[0]))
    big.sort(key=lambda s: (round(s[1] / 30), s[0]))

    def op_input(name, lead):
        oi = setup.operations.createInput('jet2d')
        oi.tool = tool
        oi.displayName = name
        oi.parameters.itemByName('tool_feedCutting').expression = '%g' % feed
        oi.parameters.itemByName('entry_distance').expression = '%g mm' % lead
        oi.parameters.itemByName('preserveOrder').expression = 'true'
        return oi

    n_chain = 0
    for name, lead, loops in (('1 small inside cuts', LEAD_SMALL, small), ('2 holes', LEAD_BIG, big)):
        if not loops:
            continue
        oi = op_input(name, lead)
        cv = adsk.cam.CadContours2dParameterValue.cast(oi.parameters.itemByName('contours').value)
        sels = cv.getCurveSelections()
        for _, _, lp in loops:
            ch = sels.createNewChainSelection()
            ch.inputGeometry = [lp.edges.item(0)]
            ch.isReverted = n_chain not in flip
            n_chain += 1
        cv.applyCurveSelections(sels)
        setup.operations.add(oi)
    oi = op_input('3 outlines', LEAD_OUT)
    cv = adsk.cam.CadContours2dParameterValue.cast(oi.parameters.itemByName('contours').value)
    sels = cv.getCurveSelections()
    for b, f in outer:
        fc = sels.createNewFaceContourSelection()
        fc.loopType = adsk.cam.LoopTypes.OnlyOutsideLoops
        fc.sideType = adsk.cam.SideTypes.AlwaysOutsideSideType
        fc.inputGeometry = [f]
    cv.applyCurveSelections(sels)
    setup.operations.add(oi)

    fut = cam.generateAllToolpaths(False)
    t0 = time.time()
    while not fut.isGenerationCompleted and time.time() - t0 < 120:
        adsk.doEvents()
        time.sleep(0.1)
    for i in range(setup.operations.count):
        op = setup.operations.item(i)
        print('%-20s valid %s, toolpath %s, warning %s' % (op.name, op.isToolpathValid, op.hasToolpath, op.hasWarning))

    pl = adsk.cam.CAMManager.get().libraryManager.postLibrary
    url = None
    for a in pl.childAssetURLs(pl.urlByLocation(adsk.cam.LibraryLocations.LocalLibraryLocation)):
        if a.toString().endswith(POST):
            url = a
    assert url is not None, POST
    ni = cam.ncPrograms.createInput()
    ni.displayName = job
    ni.parameters.itemByName('nc_program_filename').value.value = job
    ni.parameters.itemByName('nc_program_openInEditor').value.value = False
    ni.operations = [setup]
    nc = cam.ncPrograms.add(ni)
    nc.postConfiguration = pl.postConfigurationAtURL(url)
    src = os.path.join(os.path.expanduser('~'), 'Documents', 'Fusion 360', 'NC Programs', job + '.nc')
    before = os.path.getmtime(src) if os.path.exists(src) else 0
    nc.postProcess(adsk.cam.NCProgramPostProcessOptions.create())
    for _ in range(80):
        adsk.doEvents()
        time.sleep(0.1)
        if os.path.exists(src) and os.path.getmtime(src) > before:
            break
    time.sleep(0.5)
    assert os.path.exists(src) and os.path.getmtime(src) > before, 'no fresh G-code at ' + src
    dst = os.path.join(HERE, job + '.nc')
    shutil.copyfile(src, dst)
    bbs = [b.boundingBox for b in bodies]
    sheet = [max(bb.maxPoint.x for bb in bbs) * 10 - ox + MARGIN, max(bb.maxPoint.y for bb in bbs) * 10 - oy + MARGIN]
    with open(os.path.join(HERE, job + '.expected.json'), 'w', encoding='utf-8') as fh:
        json.dump({'job': job, 'kerf': kerf, 'feed': feed, 'margin': MARGIN, 'sheet_needed': sheet, 'loops': expected}, fh, indent=1)
    print('kerf %.2f, feed %g, zero at lower-left of stock (parts start %.0f mm in); %d small inside, %d holes, %d outlines' % (
        kerf, feed, MARGIN, len(small), len(big), len(outer)))
    print('posted %s (%d bytes); sheet needed at least %.0f x %.0f mm' % (dst, os.path.getsize(dst), sheet[0], sheet[1]))
    return setup
