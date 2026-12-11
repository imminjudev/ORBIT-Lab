const MOBILE_BREAKPOINT = "(max-width: 700px)";

export function initializeResponsiveLayout() {
    const sidebar = document.getElementById("app-sidebar");
    const navigation = sidebar?.querySelector(".navigation");

    if (!sidebar || !navigation) return;

    const mobile = window.matchMedia(MOBILE_BREAKPOINT);

    navigation.id = "primary-navigation";

    const toggle = document.createElement("button");

    toggle.type = "button";
    toggle.className = "mobile-menu-toggle";
    toggle.setAttribute("aria-controls", navigation.id);

    sidebar.insertBefore(toggle, navigation);

    function setExpanded(expanded) {
        navigation.hidden = mobile.matches && !expanded;

        toggle.setAttribute(
            "aria-expanded",
            String(!navigation.hidden)
        );

        toggle.textContent = navigation.hidden
            ? "메뉴 열기"
            : "메뉴 닫기";
    }

    function synchronizeLayout() {
        toggle.hidden = !mobile.matches;
        setExpanded(!mobile.matches);
    }

    toggle.addEventListener("click", () => {
        setExpanded(navigation.hidden);
    });

    navigation.addEventListener("click", event => {
        if (mobile.matches &&
            event.target.closest("a")) {
            setExpanded(false);
        }
    });

    sidebar.addEventListener("keydown", event => {
        if (event.key === "Escape" &&
            mobile.matches &&
            !navigation.hidden) {
            setExpanded(false);
            toggle.focus();
        }
    });

    mobile.addEventListener("change", synchronizeLayout);

    synchronizeLayout();
}

export function initializeConnectionNotice(onRetry) {
    const header = document.getElementById("app-header");

    const notice = document.createElement("section");
    notice.id = "connection-notice";
    notice.className = "connection-notice";
    notice.hidden = true;

    const information = document.createElement("div");
    information.className = "connection-notice-information";

    const title = document.createElement("strong");
    title.id = "connection-notice-title";
    title.textContent = "서버 연결 실패";

    const message = document.createElement("p");
    message.id = "connection-notice-message";
    message.setAttribute("role", "status");
    message.setAttribute("aria-live", "polite");

    const retry = document.createElement("button");
    retry.type = "button";
    retry.id = "connection-retry-button";
    retry.className = "button";
    retry.textContent = "다시 연결";

    retry.addEventListener("click", onRetry);

    information.append(title, message);
    notice.append(information, retry);

    header.after(notice);
}

export function showConnectionNotice(message) {
    const notice = document.getElementById("connection-notice");
    const element = document.getElementById("connection-notice-message");

    if (!notice || !element) return;

    if (element.textContent !== message) {
        element.textContent = message;
    }

    notice.hidden = false;
}

export function hideConnectionNotice() {
    const notice = document.getElementById("connection-notice");

    if (notice) {
        notice.hidden = true;
    }
}

export function setConnectionRetryLoading(loading) {
    const button = document.getElementById("connection-retry-button");

    if (!button) return;

    button.disabled = loading;
    button.textContent = loading
        ? "연결 확인 중..."
        : "다시 연결";
}

export function initializeTableAccessibility() {
    const selectors = [
        ".table-scroll",
        ".job-table-wrapper",
        ".result-table-wrapper",
        ".schedule-timeline-wrapper"
    ];

    document.querySelectorAll(selectors.join(","))
        .forEach(element => {
            element.tabIndex = 0;
            element.setAttribute("role", "region");

            if (!element.hasAttribute("aria-label")) {
                element.setAttribute(
                    "aria-label",
                    "가로 스크롤 가능 데이터 영역"
                );
            }
        });
}