import { useCallback, useEffect, useRef, useState } from 'react';

const ENGINE_HTTP = import.meta.env.VITE_ENGINE_HTTP || '';
const ENGINE_WS = import.meta.env.VITE_ENGINE_WS ||
  `${window.location.protocol === 'https:' ? 'wss' : 'ws'}://${window.location.host}/ws`;

export function useMineSocket() {
  const [simState, setSimState] = useState(null);
  const [blocksData, setBlocksData] = useState(null);
  const [drillholes, setDrillholes] = useState([]);
  const [connected, setConnected] = useState(false);
  const [lastAck, setLastAck] = useState(null);
  const wsRef = useRef(null);
  const retryRef = useRef(null);

  const loadStaticGeology = useCallback(async () => {
    try {
      const [bRes, dRes] = await Promise.all([
        fetch(`${ENGINE_HTTP}/api/geology/blocks`),
        fetch(`${ENGINE_HTTP}/api/geology/drillholes`),
      ]);
      if (bRes.ok) {
        const bj = await bRes.json();
        setBlocksData(bj);
      }
      if (dRes.ok) {
        const dj = await dRes.json();
        setDrillholes(dj.drillholes || []);
      }
    } catch (err) {
      console.warn('Geology initial fetch pending engine startup:', err);
    }
  }, []);

  useEffect(() => {
    let active = true;

    const connect = () => {
      if (!active) return;
      const ws = new WebSocket(ENGINE_WS);
      wsRef.current = ws;

      ws.onopen = () => {
        if (!active) return;
        setConnected(true);
        loadStaticGeology();
      };

      ws.onmessage = (evt) => {
        if (!active) return;
        try {
          const msg = JSON.parse(evt.data);
          if (msg.type === 'state') {
            setSimState(msg);
          } else if (msg.type === 'ack') {
            setLastAck(msg);
          }
        } catch (err) {
          console.error('Bad WS payload:', err);
        }
      };

      ws.onclose = () => {
        if (!active) return;
        setConnected(false);
        retryRef.current = setTimeout(connect, 1500);
      };

      ws.onerror = () => {
        ws.close();
      };
    };

    connect();
    return () => {
      active = false;
      if (retryRef.current) clearTimeout(retryRef.current);
      if (wsRef.current) wsRef.current.close();
    };
  }, [loadStaticGeology]);

  const sendCommand = useCallback(async (cmd) => {
    const ws = wsRef.current;
    if (ws && ws.readyState === WebSocket.OPEN) {
      ws.send(JSON.stringify(cmd));
      return { ok: true };
    }
    try {
      const res = await fetch(`${ENGINE_HTTP}/api/command`, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(cmd),
      });
      return await res.json();
    } catch (err) {
      return { ok: false, error: String(err) };
    }
  }, []);

  return { simState, blocksData, drillholes, connected, lastAck, sendCommand, reloadGeology: loadStaticGeology };
}
