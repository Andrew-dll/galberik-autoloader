async function launchPayload(name) {
  const url = `http://127.0.0.1:9021/?uri=file:///user/data/galberik/launcher/${name}`;
  for (let attempt = 0; attempt < 20; attempt += 1) {
    try {
      const response = await fetch(url);
      if (response.ok) return;
    } catch {}
    await new Promise((resolve) => setTimeout(resolve, 500));
  }
  throw new Error(`Failed to launch payload: ${name}`);
}

async function runLauncher() {
  const payloads = window.LAUNCHER_PAYLOADS || [];
  for (let i = 0; i < payloads.length; i += 1) {
    const payload = payloads[i];
    logger.info(`Launching payload: ${payload.name}`);
    await launchPayload(payload.name);
    if (i + 1 < payloads.length && payload.delay > 0)
      await new Promise((resolve) => setTimeout(resolve, payload.delay * 1000));
  }
}
