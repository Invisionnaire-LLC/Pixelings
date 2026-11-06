// Notifications when an agent starts asking you something (a permission
// or a question), for when the deck is out of sight. main.js shows them;
// this picks which agents are new to asking.

// The agents in `agents` that ask now and did not ask the same thing in
// `before` (sid → ask, from the last look). Returns them and the new map.
export function newAsks(before, agents) {
  const now = new Map()
  const fresh = []
  for (const a of agents) {
    if (!a.ask) continue
    now.set(a.sid, a.ask)
    if (before.get(a.sid) !== a.ask) fresh.push(a)
  }
  return { fresh, asking: now }
}

// What the notification says.
export function askText(agent) {
  const who = agent.title || agent.folder || 'An agent'
  return {
    title: who,
    body: agent.ask === 'permission' ? 'Needs your permission' : 'Has a question for you',
  }
}
