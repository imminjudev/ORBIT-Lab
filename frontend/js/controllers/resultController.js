
import {
    loadResults,
    loadResult,
    downloadReport
} from "../models/resultModel.js";

import {
    renderResultList,
    renderResultDashboard,
    highlightSelectedResult,
    hideResultDashboard,
    setResultLoading,
    setListLoading,
    showResultError
} from "../views/resultView.js";

const $ = id => document.getElementById(id);

const state = {
    page: 0,
    size: 20,
    analysisType: "",
    selectedJobId: null,
    selectedResult: null,
    listLoading: false,
    detailRevision: 0,
    lastListResponse: null,
    lastFilters: null,
    pendingDetails: new Map()
};

function getFilters() {
    return {
        page: state.page,
        size: state.size,
        analysisType: state.analysisType
    };
}

function updateResultUrl(jobId) {
    const url = new URL(window.location.href);

    if (jobId) {
        url.searchParams.set("jobId", jobId);
    } else {
        url.searchParams.delete("jobId");
    }

    history.replaceState(null, "", url);
}

async function refreshList() {
    if (state.listLoading) return;

    state.listLoading = true;
    setListLoading(true);
    showResultError("result-list-error", null);

    try {
        let response = await loadResults(getFilters());

        if (response.totalPages > 0 &&
            state.page >= response.totalPages) {

            state.page = response.totalPages - 1;
            response = await loadResults(getFilters());
        }

        state.page = response.totalPages === 0
            ? 0
            : response.page;

        state.lastListResponse = response;
        state.lastFilters = getFilters();

        renderResultList(
            response,
            state.selectedJobId,
            selectResult
        );
    } catch (error) {
        if (state.lastFilters && state.lastListResponse) {
            Object.assign(state, state.lastFilters);

            $("result-type-filter").value = state.analysisType;
            $("result-page-size").value = String(state.size);

            renderResultList(
                state.lastListResponse,
                state.selectedJobId,
                selectResult
            );
        }

        showResultError("result-list-error", error);
    } finally {
        state.listLoading = false;
        setListLoading(false);
    }
}

function requestResult(jobId) {
    if (state.pendingDetails.has(jobId)) {
        return state.pendingDetails.get(jobId);
    }

    const request = loadResult(jobId).finally(() => {
        state.pendingDetails.delete(jobId);
    });

    state.pendingDetails.set(jobId, request);

    return request;
}

async function selectResult(jobId, scroll = true) {
    if (!jobId) return;

    const previousJobId = state.selectedJobId;

    state.selectedJobId = jobId;
    const revision = ++state.detailRevision;

    updateResultUrl(jobId);
    highlightSelectedResult(jobId);
    showResultError("result-detail-error", null);

    if (previousJobId !== jobId) {
        state.selectedResult = null;
        hideResultDashboard();
    }

    setResultLoading(true);

    try {
        const response = await requestResult(jobId);

        if (revision !== state.detailRevision) return;

        renderResultDashboard(response);
        state.selectedResult = response;

        if (scroll) {
            $("result-dashboard").scrollIntoView({
                behavior: "smooth",
                block: "start"
            });
        }
    } catch (error) {
        if (revision !== state.detailRevision) return;

        showResultError("result-detail-error", error);

        if (!state.selectedResult) {
            hideResultDashboard();
        }
    } finally {
        if (revision === state.detailRevision) {
            setResultLoading(false);
        }
    }
}

function closeResult() {
    state.selectedJobId = null;
    state.selectedResult = null;
    state.detailRevision++;

    updateResultUrl(null);
    hideResultDashboard();
    highlightSelectedResult(null);
    setResultLoading(false);
    showResultError("result-detail-error", null);
}

function applyFilters() {
    if (state.listLoading) return;

    state.analysisType = $("result-type-filter").value;
    state.size = Number($("result-page-size").value);
    state.page = 0;

    refreshList();
}

function changePage(offset) {
    if (state.listLoading) return;

    const nextPage = state.page + offset;

    if (nextPage < 0) return;

    const totalPages = state.lastListResponse?.totalPages ?? 0;

    if (nextPage >= totalPages) return;

    state.page = nextPage;
    refreshList();
}

function bindEvents() {
    $("refresh-results").addEventListener("click", () => {
        refreshList();

        if (state.selectedJobId) {
            selectResult(state.selectedJobId, false);
        }
    });

    $("result-type-filter").addEventListener(
        "change", applyFilters
    );

    $("result-page-size").addEventListener(
        "change", applyFilters
    );

    $("result-previous").addEventListener("click", () => {
        changePage(-1);
    });

    $("result-next").addEventListener("click", () => {
        changePage(1);
    });

    $("close-result").addEventListener("click", closeResult);

    $("download-report").addEventListener("click", () => {
        if (!state.selectedResult) return;

        try {
            downloadReport(state.selectedResult);
        } catch (error) {
            showResultError("result-detail-error", error);
        }
    });
}

function initialize() {
    bindEvents();

    const params = new URLSearchParams(window.location.search);
    const jobId = params.get("jobId");

    if (jobId) {
        selectResult(jobId);
    }

    refreshList();
}

initialize();
