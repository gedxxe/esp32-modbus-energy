import Icon from "./Icon.jsx";
import { useText } from "../ui.js";

export default function NavTabs({ view, onNavigate }) {
  const { t } = useText();
  return <nav className="main-nav" aria-label={t("pages")}>
    {["overview", "setup", "device"].map(page => (
      <button key={page} type="button" className="nav-tab" id={`nav-${page}`}
        aria-current={view === page ? "page" : undefined} onClick={() => onNavigate(page)}>
        <Icon name={page} /><span>{t(page)}</span>
      </button>
    ))}
  </nav>;
}
