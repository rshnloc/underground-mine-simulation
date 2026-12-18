import React, { useEffect, useRef, useState } from 'react';
import * as THREE from 'three';
import { OrbitControls } from 'three/examples/jsm/controls/OrbitControls.js';

function gradeColor(cuEq) {
  const t = Math.max(0, Math.min(1, (cuEq - 0.4) / 2.8));
  const c = new THREE.Color();
  if (t < 0.35) {
    c.lerpColors(new THREE.Color('#0ea5e9'), new THREE.Color('#10b981'), t / 0.35);
  } else if (t < 0.7) {
    c.lerpColors(new THREE.Color('#10b981'), new THREE.Color('#f59e0b'), (t - 0.35) / 0.35);
  } else {
    c.lerpColors(new THREE.Color('#f59e0b'), new THREE.Color('#ef4444'), (t - 0.7) / 0.3);
  }
  return c;
}

function rmrColor(rmr) {
  const t = Math.max(0, Math.min(1, (rmr - 35) / 45));
  const c = new THREE.Color();
  if (t < 0.5) c.lerpColors(new THREE.Color('#ef4444'), new THREE.Color('#f59e0b'), t * 2);
  else c.lerpColors(new THREE.Color('#f59e0b'), new THREE.Color('#10b981'), (t - 0.5) * 2);
  return c;
}

function edgeTelemetryColor(edge, mode) {
  if (!edge.vent_ok && mode !== 'status') return new THREE.Color('#ef4444');
  if (mode === 'velocity') {
    const v = edge.velocity_ms || 0;
    if (v < 0.45) return new THREE.Color('#ef4444');
    if (v < 1.0) return new THREE.Color('#f59e0b');
    if (v < 2.5) return new THREE.Color('#10b981');
    return new THREE.Color('#38bdf8');
  }
  if (mode === 'temp') {
    const wb = edge.wet_bulb_c || 15;
    if (wb > 28.5) return new THREE.Color('#ef4444');
    if (wb > 24.0) return new THREE.Color('#f59e0b');
    if (wb > 19.0) return new THREE.Color('#22d3ee');
    return new THREE.Color('#3b82f6');
  }
  if (mode === 'co') {
    const co = edge.co_ppm || 0;
    if (co > 25) return new THREE.Color('#ef4444');
    if (co > 10) return new THREE.Color('#f59e0b');
    return new THREE.Color('#10b981');
  }
  // status mode
  if (!edge.vent_ok) return new THREE.Color('#ef4444');
  if (edge.is_surface) return new THREE.Color('#475569');
  if (edge.is_vent_raise) return new THREE.Color('#06b6d4');
  if (edge.is_ore_heading) return new THREE.Color('#f59e0b');
  return new THREE.Color('#3b82f6');
}

function createEquipmentMesh(eq) {
  const group = new THREE.Group();
  const isTruck = eq.type === 'TRUCK';
  const isLhd = eq.type === 'LHD';
  const isJumbo = eq.type === 'JUMBO';
  const isFan = eq.type === 'MAIN_FAN' || eq.type === 'AUX_FAN';

  if (isTruck) {
    const body = new THREE.Mesh(
      new THREE.BoxGeometry(2.8, 1.8, 5.4),
      new THREE.MeshStandardMaterial({ color: '#eab308', roughness: 0.4, metalness: 0.3 })
    );
    body.position.y = 1.1;
    group.add(body);

    const payload = new THREE.Mesh(
      new THREE.BoxGeometry(2.4, 1.0, 3.2),
      new THREE.MeshStandardMaterial({ color: '#f59e0b', roughness: 0.7 })
    );
    payload.position.set(0, 2.2, -0.7);
    payload.name = 'payload';
    group.add(payload);

    const cab = new THREE.Mesh(
      new THREE.BoxGeometry(2.4, 1.5, 1.6),
      new THREE.MeshStandardMaterial({ color: '#0ea5e9', emissive: '#0284c7', emissiveIntensity: 0.4 })
    );
    cab.position.set(0, 1.6, 2.1);
    group.add(cab);
  } else if (isLhd) {
    const body = new THREE.Mesh(
      new THREE.BoxGeometry(2.5, 1.5, 4.6),
      new THREE.MeshStandardMaterial({ color: '#f97316', roughness: 0.4, metalness: 0.3 })
    );
    body.position.y = 1.0;
    group.add(body);
    const bucket = new THREE.Mesh(
      new THREE.BoxGeometry(2.7, 1.1, 1.4),
      new THREE.MeshStandardMaterial({ color: '#cbd5e1', metalness: 0.6, roughness: 0.3 })
    );
    bucket.position.set(0, 0.8, 2.7);
    group.add(bucket);
  } else if (isJumbo) {
    const body = new THREE.Mesh(
      new THREE.BoxGeometry(2.3, 1.6, 4.2),
      new THREE.MeshStandardMaterial({ color: '#38bdf8', roughness: 0.4 })
    );
    body.position.y = 1.0;
    group.add(body);
    const boomGeo = new THREE.CylinderGeometry(0.15, 0.15, 4.0, 8);
    boomGeo.rotateX(Math.PI / 2);
    const boom1 = new THREE.Mesh(boomGeo, new THREE.MeshStandardMaterial({ color: '#e2e8f0', metalness: 0.7 }));
    boom1.position.set(-0.6, 1.4, 3.4);
    const boom2 = boom1.clone();
    boom2.position.x = 0.6;
    group.add(boom1, boom2);
  } else if (isFan) {
    const housing = new THREE.Mesh(
      new THREE.CylinderGeometry(2.4, 2.4, 2.0, 16, 1, true),
      new THREE.MeshStandardMaterial({ color: '#06b6d4', side: THREE.DoubleSide, transparent: true, opacity: 0.7 })
    );
    housing.position.y = 1.5;
    group.add(housing);
    const rotor = new THREE.Group();
    rotor.position.y = 1.5;
    rotor.name = 'rotor';
    for (let i = 0; i < 4; i++) {
      const blade = new THREE.Mesh(
        new THREE.BoxGeometry(3.8, 0.2, 0.5),
        new THREE.MeshStandardMaterial({ color: '#f8fafc', emissive: '#22d3ee', emissiveIntensity: 0.3 })
      );
      blade.rotation.y = (i * Math.PI) / 4;
      rotor.add(blade);
    }
    group.add(rotor);
  } else {
    const plantBox = new THREE.Mesh(
      new THREE.BoxGeometry(5.5, 4.5, 5.5),
      new THREE.MeshStandardMaterial({ color: '#8b5cf6', roughness: 0.5 })
    );
    plantBox.position.y = 2.25;
    group.add(plantBox);
  }

  // Status beacon ring
  const beacon = new THREE.Mesh(
    new THREE.RingGeometry(2.6, 3.2, 20),
    new THREE.MeshBasicMaterial({ color: '#10b981', side: THREE.DoubleSide })
  );
  beacon.rotation.x = -Math.PI / 2;
  beacon.position.y = 0.2;
  beacon.name = 'beacon';
  group.add(beacon);

  group.userData = { kind: 'equipment', id: eq.id };
  return group;
}

export default function MineViewport3D({ simState, blocksData, drillholes, selectedItem, onSelectItem }) {
  const mountRef = useRef(null);
  const sceneRef = useRef(null);
  const cameraRef = useRef(null);
  const controlsRef = useRef(null);

  const [showBlocks, setShowBlocks] = useState(true);
  const [showDrillholes, setShowDrillholes] = useState(true);
  const [showPlanned, setShowPlanned] = useState(true);
  const [showAirflow, setShowAirflow] = useState(true);
  const [blockMode, setBlockMode] = useState('cu'); // cu | rmr | mined
  const [tunnelMode, setTunnelMode] = useState('status'); // status | velocity | temp | co
  const [cutoffFilter, setCutoffFilter] = useState(0.65);
  const [sliceY, setSliceY] = useState(0);

  const dynamicRefs = useRef({
    blockMesh: null,
    blockMeta: [],
    minedMap: new Map(),
    tunnelGroup: null,
    equipGroup: null,
    equipMeshes: new Map(),
    drillGroup: null,
    airflowPoints: null,
    airflowParticles: [],
    romCone: null,
    wasteCone: null,
    latestState: null,
    latestBlocks: null,
    settings: { showBlocks, showDrillholes, showPlanned, showAirflow, blockMode, tunnelMode, cutoffFilter, sliceY },
  });

  dynamicRefs.current.settings = { showBlocks, showDrillholes, showPlanned, showAirflow, blockMode, tunnelMode, cutoffFilter, sliceY };
  dynamicRefs.current.latestState = simState;
  dynamicRefs.current.latestBlocks = blocksData;

  // Initialize Three.js scene once
  useEffect(() => {
    const container = mountRef.current;
    if (!container) return;

    const scene = new THREE.Scene();
    scene.background = new THREE.Color('#060a10');
    scene.fog = new THREE.FogExp2('#060a10', 0.0014);
    sceneRef.current = scene;

    const camera = new THREE.PerspectiveCamera(48, container.clientWidth / container.clientHeight, 0.5, 1500);
    camera.position.set(-45, 72, 215);
    cameraRef.current = camera;

    const renderer = new THREE.WebGLRenderer({ antialias: true, powerPreference: 'high-performance' });
    renderer.setSize(container.clientWidth, container.clientHeight);
    renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 2));
    container.appendChild(renderer.domElement);

    const controls = new OrbitControls(camera, renderer.domElement);
    controls.enableDamping = true;
    controls.dampingFactor = 0.08;
    controls.target.set(82, -55, 68);
    controls.update();
    controlsRef.current = controls;

    // Lights
    scene.add(new THREE.AmbientLight('#b8c7e0', 0.85));
    const dirLight = new THREE.DirectionalLight('#fff8eb', 1.35);
    dirLight.position.set(120, 180, 140);
    scene.add(dirLight);
    const underLight = new THREE.DirectionalLight('#38bdf8', 0.45);
    underLight.position.set(-80, -140, -60);
    scene.add(underLight);

    // Surface topography grid at y = 0
    const grid = new THREE.GridHelper(280, 28, '#1e3a5f', '#0f2036');
    grid.position.set(88, 0, 72);
    scene.add(grid);

    // Subtle underground domain bounding box wireframe [0..192, -128..0, 0..144]
    const boxGeo = new THREE.BoxGeometry(192, 128, 144);
    const boxEdges = new THREE.EdgesGeometry(boxGeo);
    const domainFrame = new THREE.LineSegments(
      boxEdges,
      new THREE.LineBasicMaterial({ color: '#1e293b', transparent: true, opacity: 0.45 })
    );
    domainFrame.position.set(96, -64, 72);
    scene.add(domainFrame);

    // Surface ROM stockpile & Waste dump cones
    const romCone = new THREE.Mesh(
      new THREE.ConeGeometry(10, 8, 16),
      new THREE.MeshStandardMaterial({ color: '#d97706', roughness: 0.85 })
    );
    romCone.position.set(-18, 4, 28);
    scene.add(romCone);
    dynamicRefs.current.romCone = romCone;

    const wasteCone = new THREE.Mesh(
      new THREE.ConeGeometry(11, 7, 16),
      new THREE.MeshStandardMaterial({ color: '#64748b', roughness: 0.9 })
    );
    wasteCone.position.set(-18, 3.5, 52);
    scene.add(wasteCone);
    dynamicRefs.current.wasteCone = wasteCone;

    // Surface Crusher & Mill Plant Pad
    const plantMesh = new THREE.Mesh(
      new THREE.BoxGeometry(14, 7, 12),
      new THREE.MeshStandardMaterial({ color: '#7c3aed', roughness: 0.45, metalness: 0.3 })
    );
    plantMesh.position.set(-22, 3.5, 14);
    scene.add(plantMesh);

    const tunnelGroup = new THREE.Group();
    const equipGroup = new THREE.Group();
    const drillGroup = new THREE.Group();
    scene.add(tunnelGroup, equipGroup, drillGroup);
    dynamicRefs.current.tunnelGroup = tunnelGroup;
    dynamicRefs.current.equipGroup = equipGroup;
    dynamicRefs.current.drillGroup = drillGroup;

    // Airflow Particles (300 particles)
    const numParticles = 300;
    const pPos = new Float32Array(numParticles * 3);
    const pCol = new Float32Array(numParticles * 3);
    const pGeo = new THREE.BufferGeometry();
    pGeo.setAttribute('position', new THREE.BufferAttribute(pPos, 3));
    pGeo.setAttribute('color', new THREE.BufferAttribute(pCol, 3));
    const pMat = new THREE.PointsMaterial({
      size: 2.2,
      vertexColors: true,
      transparent: true,
      opacity: 0.9,
      depthWrite: false,
    });
    const airflowPoints = new THREE.Points(pGeo, pMat);
    scene.add(airflowPoints);
    dynamicRefs.current.airflowPoints = airflowPoints;

    const particles = [];
    for (let i = 0; i < numParticles; i++) {
      particles.push({ edgeIdx: i, t: Math.random() });
    }
    dynamicRefs.current.airflowParticles = particles;

    // Raycasting click handler
    const raycaster = new THREE.Raycaster();
    const mouse = new THREE.Vector2();
    let downPos = { x: 0, y: 0 };

    const onPointerDown = (e) => {
      downPos = { x: e.clientX, y: e.clientY };
    };

    const onPointerUp = (e) => {
      const dist = Math.hypot(e.clientX - downPos.x, e.clientY - downPos.y);
      if (dist > 5) return; // drag orbit, not click
      const rect = renderer.domElement.getBoundingClientRect();
      mouse.x = ((e.clientX - rect.left) / rect.width) * 2 - 1;
      mouse.y = -((e.clientY - rect.top) / rect.height) * 2 + 1;
      raycaster.setFromCamera(mouse, camera);

      // Priority: Equipment -> Tunnels -> Geology Blocks
      const eqHits = raycaster.intersectObjects(equipGroup.children, true);
      if (eqHits.length > 0) {
        let obj = eqHits[0].object;
        while (obj && !obj.userData?.kind) obj = obj.parent;
        if (obj?.userData?.id) {
          onSelectItem({ kind: 'equipment', id: obj.userData.id });
          return;
        }
      }

      const tunHits = raycaster.intersectObjects(tunnelGroup.children, false);
      if (tunHits.length > 0 && tunHits[0].object.userData?.id) {
        onSelectItem({ kind: 'edge', id: tunHits[0].object.userData.id });
        return;
      }

      const bm = dynamicRefs.current.blockMesh;
      if (bm && bm.visible) {
        const bHits = raycaster.intersectObject(bm, false);
        if (bHits.length > 0 && bHits[0].instanceId !== undefined) {
          const blk = dynamicRefs.current.blockMeta[bHits[0].instanceId];
          if (blk) {
            onSelectItem({ kind: 'block', id: blk.id, data: blk });
            return;
          }
        }
      }
    };

    renderer.domElement.addEventListener('pointerdown', onPointerDown);
    renderer.domElement.addEventListener('pointerup', onPointerUp);

    const onResize = () => {
      if (!container) return;
      camera.aspect = container.clientWidth / container.clientHeight;
      camera.updateProjectionMatrix();
      renderer.setSize(container.clientWidth, container.clientHeight);
    };
    window.addEventListener('resize', onResize);

    // Animation Loop
    let rafId = 0;
    const clock = new THREE.Clock();
    const animate = () => {
      rafId = requestAnimationFrame(animate);
      const dt = Math.min(0.05, clock.getDelta());
      controls.update();

      // Animate fans & airflow particles
      const st = dynamicRefs.current.latestState;
      const { showAirflow: showAir } = dynamicRefs.current.settings;
      if (airflowPoints) {
        airflowPoints.visible = showAir && !!st;
      }

      if (st && st.mine) {
        const nodeMap = new Map(st.mine.nodes.map((n) => [n.id, n]));
        const activeAirEdges = st.mine.edges.filter((e) => !e.is_surface && e.progress > 0.05 && Math.abs(e.airflow_m3s) > 0.1);

        if (showAir && activeAirEdges.length > 0 && airflowPoints) {
          const posAttr = airflowPoints.geometry.getAttribute('position');
          const colAttr = airflowPoints.geometry.getAttribute('color');
          const parts = dynamicRefs.current.airflowParticles;

          for (let i = 0; i < parts.length; i++) {
            const p = parts[i];
            const e = activeAirEdges[i % activeAirEdges.length];
            const na = nodeMap.get(e.from);
            const nb = nodeMap.get(e.to);
            if (!na || !nb) continue;

            const dir = e.airflow_m3s >= 0 ? 1 : -1;
            const spd = Math.min(3.0, Math.max(0.15, (e.velocity_ms || 0.4) * 0.28));
            p.t = (p.t + dir * spd * dt + 1) % 1;

            const progT = p.t * e.progress;
            const x = na.x + (nb.x - na.x) * progT;
            const y = na.y + (nb.y - na.y) * progT;
            const z = na.z + (nb.z - na.z) * progT;
            posAttr.setXYZ(i, x, y, z);

            if (!e.vent_ok || e.co_ppm > 25) {
              colAttr.setXYZ(i, 1.0, 0.25, 0.25);
            } else if (e.co_ppm > 10) {
              colAttr.setXYZ(i, 1.0, 0.72, 0.15);
            } else {
              colAttr.setXYZ(i, 0.22, 0.85, 0.98);
            }
          }
          posAttr.needsUpdate = true;
          colAttr.needsUpdate = true;
        }

        // Spin fan rotors
        for (const eq of st.fleet || []) {
          const mesh = dynamicRefs.current.equipMeshes.get(eq.id);
          if (mesh) {
            const rotor = mesh.getObjectByName('rotor');
            if (rotor && eq.status === 'OPERATING') {
              rotor.rotation.y += dt * 10.0 * (eq.rpm_ratio || 1.0);
            }
          }
        }
      }

      renderer.render(scene, camera);
    };
    animate();

    return () => {
      cancelAnimationFrame(rafId);
      window.removeEventListener('resize', onResize);
      renderer.domElement.removeEventListener('pointerdown', onPointerDown);
      renderer.domElement.removeEventListener('pointerup', onPointerUp);
      controls.dispose();
      renderer.dispose();
      if (renderer.domElement.parentNode === container) {
        container.removeChild(renderer.domElement);
      }
    };
  }, [onSelectItem]);

  // Render Drillholes once loaded
  useEffect(() => {
    const group = dynamicRefs.current.drillGroup;
    if (!group) return;
    while (group.children.length > 0) group.remove(group.children[0]);
    group.visible = showDrillholes;
    if (!drillholes || drillholes.length === 0) return;

    const byHole = new Map();
    for (const s of drillholes) {
      if (!byHole.has(s.hole_id)) byHole.set(s.hole_id, []);
      byHole.get(s.hole_id).push(s);
    }

    for (const [, samples] of byHole.entries()) {
      samples.sort((a, b) => a.from_m - b.from_m);
      const pts = [new THREE.Vector3(samples[0].collar_x, samples[0].collar_y, samples[0].collar_z)];
      const cols = [new THREE.Color('#475569')];
      for (const s of samples) {
        pts.push(new THREE.Vector3(s.x, s.y, s.z));
        cols.push(s.cu_pct >= 0.8 ? gradeColor(s.cu_pct * 1.4) : new THREE.Color('#334155'));
      }
      const geo = new THREE.BufferGeometry().setFromPoints(pts);
      const cArr = new Float32Array(cols.length * 3);
      cols.forEach((c, idx) => {
        cArr[idx * 3] = c.r;
        cArr[idx * 3 + 1] = c.g;
        cArr[idx * 3 + 2] = c.b;
      });
      geo.setAttribute('color', new THREE.BufferAttribute(cArr, 3));
      const line = new THREE.Line(geo, new THREE.LineBasicMaterial({ vertexColors: true, transparent: true, opacity: 0.65 }));
      group.add(line);
    }
  }, [drillholes, showDrillholes]);

  // Rebuild InstancedMesh for Geological Blocks when blocksData / filter / slice changes
  useEffect(() => {
    const scene = sceneRef.current;
    if (!scene) return;
    if (dynamicRefs.current.blockMesh) {
      scene.remove(dynamicRefs.current.blockMesh);
      dynamicRefs.current.blockMesh.geometry.dispose();
      dynamicRefs.current.blockMesh.material.dispose();
      dynamicRefs.current.blockMesh = null;
    }

    if (!showBlocks || !blocksData?.blocks?.length) return;

    // Track latest mined_frac from live state
    const minedMap = dynamicRefs.current.minedMap;
    const filtered = blocksData.blocks.filter((b) => {
      const mFrac = minedMap.get(b.id) ?? b.mined_frac ?? 0;
      if (b.y > sliceY + 4) return false;
      if (blockMode === 'mined') return mFrac >= 0.01 || b.cu_eq_pct >= cutoffFilter;
      return b.cu_eq_pct >= cutoffFilter || mFrac >= 0.05;
    });

    dynamicRefs.current.blockMeta = filtered;
    if (filtered.length === 0) return;

    const geo = new THREE.BoxGeometry(7.2, 7.2, 7.2);
    const mat = new THREE.MeshStandardMaterial({
      transparent: true,
      opacity: blockMode === 'mined' ? 0.55 : 0.42,
      roughness: 0.65,
      metalness: 0.1,
      depthWrite: false,
    });
    const mesh = new THREE.InstancedMesh(geo, mat, filtered.length);
    const dummy = new THREE.Object3D();

    filtered.forEach((b, idx) => {
      const mFrac = minedMap.get(b.id) ?? b.mined_frac ?? 0;
      const isMined = mFrac >= 0.04;
      const scale = isMined ? 0.88 : 0.92;
      dummy.position.set(b.x, b.y, b.z);
      dummy.scale.setScalar(scale);
      dummy.updateMatrix();
      mesh.setMatrixAt(idx, dummy.matrix);

      if (isMined) {
        mesh.setColorAt(idx, new THREE.Color('#22d3ee'));
      } else if (blockMode === 'rmr') {
        mesh.setColorAt(idx, rmrColor(b.rmr));
      } else {
        mesh.setColorAt(idx, gradeColor(b.cu_eq_pct));
      }
    });

    mesh.instanceMatrix.needsUpdate = true;
    if (mesh.instanceColor) mesh.instanceColor.needsUpdate = true;
    scene.add(mesh);
    dynamicRefs.current.blockMesh = mesh;
  }, [blocksData, showBlocks, blockMode, cutoffFilter, sliceY]);

  // Update mined blocks, Tunnels, Equipment, Stockpiles on every live simState tick
  useEffect(() => {
    if (!simState) return;

    // 1. Update mined block colors/scales incrementally
    const minedMap = dynamicRefs.current.minedMap;
    for (const [bid, mfrac] of simState.mined_blocks || []) {
      minedMap.set(bid, mfrac);
    }
    const bm = dynamicRefs.current.blockMesh;
    if (bm && dynamicRefs.current.blockMeta.length > 0) {
      let dirtyColor = false;
      const dummy = new THREE.Object3D();
      dynamicRefs.current.blockMeta.forEach((b, idx) => {
        const mf = minedMap.get(b.id) ?? b.mined_frac ?? 0;
        if (mf >= 0.04) {
          bm.setColorAt(idx, new THREE.Color('#38bdf8'));
          dummy.position.set(b.x, b.y, b.z);
          dummy.scale.setScalar(0.55);
          dummy.updateMatrix();
          bm.setMatrixAt(idx, dummy.matrix);
          dirtyColor = true;
        }
      });
      if (dirtyColor) {
        bm.instanceMatrix.needsUpdate = true;
        if (bm.instanceColor) bm.instanceColor.needsUpdate = true;
      }
    }

    // 2. Update ROM stockpile & Waste dump cones
    if (dynamicRefs.current.romCone && simState.plant) {
      const s = Math.max(0.4, Math.min(2.2, Math.pow((simState.plant.rom_stockpile_t || 100) / 350, 0.33)));
      dynamicRefs.current.romCone.scale.set(s, s, s);
      dynamicRefs.current.romCone.position.y = 4 * s;
    }
    if (dynamicRefs.current.wasteCone && simState.plant) {
      const s = Math.max(0.3, Math.min(2.2, Math.pow(Math.max(30, simState.plant.waste_dump_t || 30) / 350, 0.33)));
      dynamicRefs.current.wasteCone.scale.set(s, s, s);
      dynamicRefs.current.wasteCone.position.y = 3.5 * s;
    }

    // 3. Rebuild Tunnels
    const tGroup = dynamicRefs.current.tunnelGroup;
    if (tGroup && simState.mine) {
      while (tGroup.children.length > 0) {
        const c = tGroup.children[0];
        tGroup.remove(c);
        c.geometry?.dispose();
        c.material?.dispose();
      }

      const nodeMap = new Map(simState.mine.nodes.map((n) => [n.id, n]));
      const upVec = new THREE.Vector3(0, 1, 0);

      for (const e of simState.mine.edges) {
        const na = nodeMap.get(e.from);
        const nb = nodeMap.get(e.to);
        if (!na || !nb) continue;

        const va = new THREE.Vector3(na.x, na.y, na.z);
        const vb = new THREE.Vector3(nb.x, nb.y, nb.z);
        const dir = new THREE.Vector3().subVectors(vb, va);
        const fullLen = dir.length();
        if (fullLen < 0.2) continue;
        const unit = dir.clone().normalize();
        const quat = new THREE.Quaternion().setFromUnitVectors(upVec, unit);

        const isSel = selectedItem?.kind === 'edge' && selectedItem?.id === e.id;

        if (e.progress > 0.01) {
          const exLen = fullLen * e.progress;
          const mid = va.clone().addScaledVector(unit, exLen * 0.5);
          const radius = e.is_vent_raise ? e.width * 0.45 : e.width * 0.52;
          const geo = e.is_vent_raise
            ? new THREE.CylinderGeometry(radius, radius, exLen, 10)
            : new THREE.BoxGeometry(e.width * 0.9, exLen, e.height * 0.85);
          const col = isSel ? new THREE.Color('#ffffff') : edgeTelemetryColor(e, tunnelMode);
          const mat = new THREE.MeshStandardMaterial({
            color: col,
            emissive: !e.vent_ok ? new THREE.Color('#7f1d1d') : (e.muck_tonnes > 1 ? new THREE.Color('#78350f') : new THREE.Color('#000000')),
            transparent: true,
            opacity: e.is_surface ? 0.5 : 0.78,
            roughness: 0.5,
          });
          const mesh = new THREE.Mesh(geo, mat);
          mesh.position.copy(mid);
          mesh.quaternion.copy(quat);
          mesh.userData = { kind: 'edge', id: e.id };
          tGroup.add(mesh);
        }

        if (showPlanned && e.progress < 0.995) {
          const remLen = fullLen * (1.0 - e.progress);
          const start = va.clone().addScaledVector(unit, fullLen * e.progress);
          const mid = start.clone().addScaledVector(unit, remLen * 0.5);
          const geo = new THREE.BoxGeometry(e.width * 0.78, remLen, e.height * 0.75);
          const mat = new THREE.MeshBasicMaterial({
            color: e.is_ore_heading ? '#f59e0b' : '#475569',
            wireframe: true,
            transparent: true,
            opacity: 0.35,
          });
          const mesh = new THREE.Mesh(geo, mat);
          mesh.position.copy(mid);
          mesh.quaternion.copy(quat);
          mesh.userData = { kind: 'edge', id: e.id };
          tGroup.add(mesh);
        }
      }
    }

    // 4. Update Equipment 3D Meshes
    const eqGroup = dynamicRefs.current.equipGroup;
    if (eqGroup && simState.fleet) {
      for (const eq of simState.fleet) {
        let mesh = dynamicRefs.current.equipMeshes.get(eq.id);
        if (!mesh) {
          mesh = createEquipmentMesh(eq);
          eqGroup.add(mesh);
          dynamicRefs.current.equipMeshes.set(eq.id, mesh);
        }
        mesh.position.set(eq.x, eq.y, eq.z);
        if (eq.type === 'TRUCK' || eq.type === 'LHD' || eq.type === 'JUMBO') {
          mesh.rotation.y = eq.heading_rad || 0;
        }
        const payload = mesh.getObjectByName('payload');
        if (payload) {
          payload.visible = (eq.carrying_tonnes || 0) > 0.5;
          payload.material.color.set(eq.carrying_is_ore ? '#f59e0b' : '#64748b');
        }
        const beacon = mesh.getObjectByName('beacon');
        if (beacon) {
          const isSel = selectedItem?.kind === 'equipment' && selectedItem?.id === eq.id;
          if (isSel) beacon.material.color.set('#ffffff');
          else if (eq.status === 'FAILED' || eq.status === 'MAINTENANCE') beacon.material.color.set('#ef4444');
          else if (eq.status === 'VENT_HOLD') beacon.material.color.set('#f59e0b');
          else if (eq.status === 'TRAVELLING' || eq.status === 'OPERATING') beacon.material.color.set('#10b981');
          else beacon.material.color.set('#38bdf8');
        }
      }
    }
  }, [simState, tunnelMode, showPlanned, selectedItem]);

  const setCameraPreset = (preset) => {
    const cam = cameraRef.current;
    const ctrl = controlsRef.current;
    if (!cam || !ctrl) return;
    if (preset === 'iso') {
      cam.position.set(-45, 72, 215);
      ctrl.target.set(82, -55, 68);
    } else if (preset === 'top') {
      cam.position.set(85, 225, 72);
      ctrl.target.set(85, -55, 72);
    } else if (preset === 'section') {
      cam.position.set(95, -45, 235);
      ctrl.target.set(95, -55, 72);
    }
    ctrl.update();
  };

  return (
    <div className="viewport-pane">
      <div ref={mountRef} style={{ width: '100%', height: '100%' }} />

      <div className="viewport-hud-top">
        <div className="hud-box row-wrap" style={{ maxWidth: 620 }}>
          <label style={{ display: 'flex', alignItems: 'center', gap: 4 }}>
            <input type="checkbox" checked={showBlocks} onChange={(e) => setShowBlocks(e.target.checked)} />
            Geology
          </label>
          <select value={blockMode} onChange={(e) => setBlockMode(e.target.value)}>
            <option value="cu">Block Color: CuEq Grade</option>
            <option value="rmr">Block Color: Rock RMR</option>
            <option value="mined">Block Color: Mined Void</option>
          </select>
          <select value={tunnelMode} onChange={(e) => setTunnelMode(e.target.value)}>
            <option value="status">Tunnels: Type & Hold</option>
            <option value="velocity">Tunnels: Air Velocity</option>
            <option value="temp">Tunnels: Wet-Bulb Temp</option>
            <option value="co">Tunnels: Gas CO ppm</option>
          </select>
          <label style={{ display: 'flex', alignItems: 'center', gap: 4 }}>
            <input type="checkbox" checked={showDrillholes} onChange={(e) => setShowDrillholes(e.target.checked)} />
            Drillholes
          </label>
          <label style={{ display: 'flex', alignItems: 'center', gap: 4 }}>
            <input type="checkbox" checked={showPlanned} onChange={(e) => setShowPlanned(e.target.checked)} />
            Planned
          </label>
          <label style={{ display: 'flex', alignItems: 'center', gap: 4 }}>
            <input type="checkbox" checked={showAirflow} onChange={(e) => setShowAirflow(e.target.checked)} />
            Airflow
          </label>
        </div>

        <div className="hud-box row-wrap">
          <button className="btn btn-sm" onClick={() => setCameraPreset('iso')}>Isometric</button>
          <button className="btn btn-sm" onClick={() => setCameraPreset('top')}>Plan View</button>
          <button className="btn btn-sm" onClick={() => setCameraPreset('section')}>Long Section</button>
        </div>
      </div>

      <div className="viewport-hud-bottom">
        <div className="hud-box row-wrap" style={{ gap: 12 }}>
          <label style={{ display: 'flex', alignItems: 'center', gap: 6, fontSize: 11 }}>
            Cutoff Filter: <span style={{ fontFamily: 'var(--font-mono)', color: '#fbbf24' }}>{cutoffFilter.toFixed(2)}% CuEq</span>
            <input
              type="range" min="0.2" max="2.4" step="0.05"
              value={cutoffFilter}
              onChange={(e) => setCutoffFilter(parseFloat(e.target.value))}
            />
          </label>
          <label style={{ display: 'flex', alignItems: 'center', gap: 6, fontSize: 11 }}>
            Elev Slice: <span style={{ fontFamily: 'var(--font-mono)', color: '#38bdf8' }}>{sliceY}m</span>
            <input
              type="range" min="-112" max="0" step="8"
              value={sliceY}
              onChange={(e) => setSliceY(parseInt(e.target.value, 10))}
            />
          </label>
        </div>

        <div className="hud-box" style={{ fontSize: 11, color: '#94a3b8' }}>
          Click any 3D tunnel, vehicle, or ore block to inspect · Drag to orbit · Scroll to zoom
        </div>
      </div>
    </div>
  );
}
