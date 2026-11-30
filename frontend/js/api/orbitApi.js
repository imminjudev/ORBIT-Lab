import { apiClient } from "./apiClient.js";


// ============================================
// Path Parameter
// ============================================

function encodeId(id) {

    return encodeURIComponent(String(id));

}


// ============================================
// System API
// ============================================

export const systemApi = Object.freeze({

    getInfo() {

        return apiClient.get(
            "/system/info"
        );

    }

});


// ============================================
// Satellite API
// ============================================

export const satelliteApi = Object.freeze({

    list(query = {}) {

        return apiClient.get(

            "/satellites",

            query

        );

    },


    getById(noradId) {

        return apiClient.get(
            `/satellites/${encodeId(noradId)}`
        );

    },


    create(data) {

        return apiClient.post(

            "/satellites",

            data

        );

    }

});


// ============================================
// Orbital Element API
// ============================================

export const orbitalElementApi = Object.freeze({

    list(query = {}) {

        return apiClient.get(

            "/orbital-elements",

            query

        );

    },


    getById(id) {

        return apiClient.get(
            `/orbital-elements/${encodeId(id)}`
        );

    },


    create(data) {

        return apiClient.post(

            "/orbital-elements",

            data

        );

    },


    listBySatellite(noradId, query = {}) {

        return apiClient.get(

            `/satellites/${encodeId(noradId)}/orbital-elements`,

            query

        );

    },


    getLatest(noradId) {

        return apiClient.get(

            `/satellites/${encodeId(noradId)}/orbital-elements/latest`

        );

    },


    getAtEpoch(noradId, epochUtc) {

        return apiClient.get(

            `/satellites/${encodeId(noradId)}/orbital-elements/at-epoch`,

            {

                epochUtc

            }

        );

    }

});


// ============================================
// Astronomical Target API
// ============================================

export const astronomicalTargetApi = Object.freeze({

    list(query = {}) {

        return apiClient.get(

            "/astronomical-targets",

            query

        );

    },


    getById(targetId) {

        return apiClient.get(

            `/astronomical-targets/${encodeId(targetId)}`

        );

    },


    create(data) {

        return apiClient.post(

            "/astronomical-targets",

            data

        );

    }

});


// ============================================
// Observation Station API
// ============================================

export const observationStationApi = Object.freeze({

    list(query = {}) {

        return apiClient.get(

            "/observation-stations",

            query

        );

    },


    getById(id) {

        return apiClient.get(

            `/observation-stations/${encodeId(id)}`

        );

    },


    create(data) {

        return apiClient.post(

            "/observation-stations",

            data

        );

    }

});


// ============================================
// Analysis API
// ============================================

export const analysisApi = Object.freeze({

    submitAstronomyJob(data) {

        return apiClient.post(

            "/analysis/jobs/astronomy",

            data

        );

    },


    listJobs(query = {}) {

        return apiClient.get(

            "/analysis/jobs",

            query

        );

    },


    getJob(jobId) {

        return apiClient.get(

            `/analysis/jobs/${encodeId(jobId)}`

        );

    },


    getResult(jobId) {

        return apiClient.get(

            `/analysis/jobs/${encodeId(jobId)}/result`

        );

    },


    listResults(query = {}) {

        return apiClient.get(

            "/analysis/results",

            query

        );

    }

});

// ============================================
// Trajectory API
// ============================================

export const trajectoryApi = Object.freeze({

    generate(query) {

        return apiClient.get(

            "/trajectory",

            query

        );

    }

});