import { CONFIG } from "../config.js";


// ============================================
// Navigation Configuration
// ============================================

const NAVIGATION = [

    {
        title: "시스템",

        items: [

            {
                path: "/",
                title: "대시보드",
                description:
                    "시스템 상태와 연구 현황을 확인합니다."
            }

        ]
    },

    {
        title: "데이터 관리",

        items: [

            {
                path: "/pages/satellites.html",
                title: "위성 관리",
                description:
                    "인공위성의 기본 정보와 NORAD 식별 번호를 관리합니다."
            },

            {
                path: "/pages/orbital-elements.html",
                title: "궤도 데이터",
                description:
                    "TLE 및 OMM 형식의 위성 궤도 요소와 관측 시점별 데이터를 관리합니다."
            },

            {
                path: "/pages/astronomical-targets.html",
                title: "천체 관리",
                description:
                    "관측 대상 천체의 적경, 적위, 겉보기 등급 등의 정보를 관리합니다."
            },

            {
                path: "/pages/observation-stations.html",
                title: "관측소 관리",
                description:
                    "천문 관측소의 위도, 경도 및 고도 정보를 관리합니다."
            }

        ]
    },

    {
        title: "연구 및 분석",

        items: [

            {
                path: "/pages/orbit-visualization.html",
                title: "궤도 시각화",
                description:
                    "인공위성의 위치와 시간에 따른 궤적을 시각적으로 확인합니다."
            },

            {
                path: "/pages/large-scale-visualization.html",
                title: "대규모 궤도 시각화",
                description:
                    "전체 우주 물체의 SGP4 예측 위치와 시간에 따른 분포를 확인합니다."
            },

            {
                path: "/pages/analysis.html",
                title: "천문 관측 분석",
                description:
                    "위성에 의한 천문 관측 간섭을 예측하고 최적의 관측 일정을 탐색합니다."
            },

            {
                path: "/pages/jobs.html",
                title: "분석 작업",
                description:
                    "분석 요청의 대기, 실행, 완료 및 실패 상태를 확인합니다."
            },

            {
                path: "/pages/results.html",
                title: "분석 결과",
                description:
                    "관측 간섭 감소율, 최적화 성능, 추천 관측 일정 및 분석의 한계를 확인합니다."
            }

        ]
    }

];


// ============================================
// Current Page
// ============================================

function getCurrentPage() {

    const path = window.location.pathname;

    const normalizedPath =
        path === "/index.html" ? "/" : path;

    return NAVIGATION

        .flatMap(group => group.items)

        .find(
            item => item.path === normalizedPath
        )

        ?? {

            path: normalizedPath,

            title: "ORBIT-Lab",

            description: ""

        };

}


// ============================================
// Sidebar
// ============================================

function renderSidebar(page) {

    const sidebar =
        document.getElementById("app-sidebar");

    const navigationHtml = NAVIGATION.map(group => `

        <section class="nav-group">

            <h2 class="nav-group-title">
                ${group.title}
            </h2>

            <ul class="nav-list">

                ${group.items.map(item => `

                    <li>

                        <a

                            href="${item.path}"

                            class="nav-link ${
                                page.path === item.path
                                    ? "active"
                                    : ""
                            }"

                            ${
                                page.path === item.path
                                    ? 'aria-current="page"'
                                    : ""
                            }

                        >

                            <span class="nav-marker"></span>

                            <span>${item.title}</span>

                        </a>

                    </li>

                `).join("")}

            </ul>

        </section>

    `).join("");

    sidebar.innerHTML = `

        <a href="/" class="brand">

            <span class="brand-name">

                ORBIT<span class="brand-accent">-Lab</span>

            </span>

            <span class="brand-description">

                위성 궤도 연구 플랫폼

            </span>

        </a>

        <nav
            class="navigation"
            aria-label="주 메뉴"
        >

            ${navigationHtml}

        </nav>

        <div class="sidebar-footer">

            <p>과학 계산 연구 플랫폼</p>

            <p>v${CONFIG.FRONTEND_VERSION}</p>

        </div>

    `;

}


// ============================================
// Header
// ============================================

function renderHeader(page) {

    const header =
        document.getElementById("app-header");

    header.innerHTML = `

        <div class="header-page">

            <span class="header-page-label">

                ORBIT-Lab

            </span>

            <span class="header-separator">

                /

            </span>

            <span class="header-page-title"></span>

        </div>

        <div class="header-status">

            <span

                id="connection-indicator"

                class="status-indicator"

                aria-hidden="true"

            ></span>

            <span

                id="connection-status"

                role="status"

            >

                서버 연결 중...

            </span>

        </div>

    `;

    header.querySelector(

        ".header-page-title"

    ).textContent = page.title;

}


// ============================================
// Footer
// ============================================

function renderFooter() {

    const footer =
        document.getElementById("app-footer");

    footer.innerHTML = `

        <p>

            ORBIT-Lab · 위성 궤도 및 천문 관측 연구 플랫폼

        </p>

        <p>

            Frontend v${CONFIG.FRONTEND_VERSION}

        </p>

    `;

}


// ============================================
// Page Information
// ============================================

function renderPageInformation(page) {

    const title =
        document.getElementById("page-title");

    const description =
        document.getElementById("page-description");

    if (title) {

        title.textContent = page.title;

    }

    if (description) {

        description.textContent =
            page.description;

    }

}


// ============================================
// Connection Status
// ============================================

export function setConnectionStatus(status) {

    const indicator =
        document.getElementById(
            "connection-indicator"
        );

    const label =
        document.getElementById(
            "connection-status"
        );

    indicator.classList.remove(

        "online",

        "offline"

    );

    switch (status) {

        case "online":

            indicator.classList.add("online");

            label.textContent =
                "서버 연결 정상";

            break;

        case "offline":

            indicator.classList.add("offline");

            label.textContent =
                "서버 연결 실패";

            break;

        default:

            label.textContent =
                "서버 연결 중...";

    }

}


// ============================================
// Layout Initialization
// ============================================

export function initializeLayout() {

    const page = getCurrentPage();

    document.title =
        `${page.title} | ORBIT-Lab`;

    renderSidebar(page);

    renderHeader(page);

    renderFooter();

    renderPageInformation(page);

}