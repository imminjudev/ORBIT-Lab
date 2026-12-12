import {

    loadResearchReports,

    validateResearchLinks

} from "../models/researchDashboardModel.js";

import {

    ResearchDashboardView

} from "../views/researchDashboardView.js";


const byId = id => document.getElementById(id);

const view = new ResearchDashboardView();

let loading = false;


function showError(error) {

    byId("rd-error").hidden = false;

    byId("rd-error").textContent =

        error.message || "연구 보고서 조회 오류";

}


async function initialize() {

    if (loading) {

        return;

    }

    loading = true;

    byId("rd-refresh").disabled = true;

    byId("rd-error").hidden = true;

    byId("rd-status").textContent =
        "연구 보고서를 불러오는 중입니다.";

    view.clear();

    try {

        const data = await loadResearchReports();

        view.renderSources(data.sources);

        const available = data.sources.filter(

            source => source.available

        ).length;

        byId("rd-status").textContent =

            `연구 보고서 ${available} / ${data.sources.length}개 확인`;

        if (!data.complete) {

            throw new Error(

                "일부 연구 보고서를 확인하지 못했습니다. "

                + "하단의 보고서 상태를 확인해 주세요."

            );

        }

        validateResearchLinks(data.reports);

        view.render(data.reports);

        byId("rd-status").textContent =

            `연구 보고서 ${available}개 조회 및 데이터 연결 검증 완료`;

    } catch (error) {

        view.clear();

        showError(error);

        byId("rd-status").textContent =
            "연구 데이터 통합에 실패했습니다.";

    } finally {

        loading = false;

        byId("rd-refresh").disabled = false;

    }

}


byId("rd-refresh").addEventListener(

    "click",

    initialize

);


byId("rd-sample-step").addEventListener(

    "change",

    event => {

        if (!view.reports || loading) {

            return;

        }

        try {

            view.renderOptimization(

                view.reports["78"],

                Number(event.target.value)

            );

        } catch (error) {

            showError(error);

        }

    }

);


initialize();