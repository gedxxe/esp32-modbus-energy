import { useText } from "../ui.js";

export default function StatusChip({ state, id }) {
  const { t } = useText();
  return <span id={id} className={`status-chip ${state}`}>
    <i className="dot" aria-hidden="true" />{t(state)}
  </span>;
}
