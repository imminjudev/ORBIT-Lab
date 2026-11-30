import {
    ManagementModel
} from "../models/managementModel.js";

import {
    ManagementView,
    formatError
} from "../views/managementView.js";


// ============================================
// Management Controller
// ============================================

export class ManagementController {

    constructor(options) {

        this.options = options;

        this.model =
            new ManagementModel(options);

        this.view =
            new ManagementView(options.columnCount);

        this.searchForm =
            document.getElementById("search-form");

        this.registrationForm =
            document.getElementById("registration-form");

        this.clearSearchButton =
            document.getElementById("clear-search-button");

        this.filters = {};

        this.currentPage = 0;

        this.requestSequence = 0;

        this.registering = false;

    }


    // ========================================
    // Initialization
    // ========================================

    initialize() {

        this.searchForm.addEventListener(

            "submit",

            event => {

                event.preventDefault();

                this.search();

            }

        );

        this.clearSearchButton.addEventListener(

            "click",

            () => {

                this.searchForm.reset();

                this.options.syncSearchForm?.();

                this.search();

            }

        );

        this.view.previousButton.addEventListener(

            "click",

            () => {

                if (this.currentPage > 0) {

                    this.load(this.currentPage - 1);

                }

            }

        );

        this.view.nextButton.addEventListener(

            "click",

            () => {

                this.load(this.currentPage + 1);

            }

        );

        this.registrationForm.addEventListener(

            "submit",

            event => {

                event.preventDefault();

                this.register();

            }

        );

        this.search();

    }


    // ========================================
    // Search
    // ========================================

    search() {

        try {

            if (!this.searchForm.reportValidity()) {

                return;

            }

            this.filters =
                this.options.readFilters(
                    new FormData(this.searchForm)
                );

            this.load(0);

        } catch (error) {

            this.requestSequence++;

            this.view.setLoading(false);

            this.view.renderListError(error);

        }

    }


    // ========================================
    // Load Page
    // ========================================

    async load(page = 0) {

        const sequence =
            ++this.requestSequence;

        this.view.setLoading(true);

        try {

            const response = await this.model.list(

                { ...this.filters },

                page

            );

            // Ignore older responses when searches overlap.
            if (sequence !== this.requestSequence) {

                return;

            }

            this.currentPage = response.page;

            this.view.renderPage(

                response,

                this.options.renderRow

            );

        } catch (error) {

            if (sequence === this.requestSequence) {

                this.view.renderListError(error);

                console.error(
                    "[ORBIT-Lab] 데이터 조회 실패",
                    error
                );

            }

        } finally {

            if (sequence === this.requestSequence) {

                this.view.setLoading(false);

            }

        }

    }


    // ========================================
    // Register Record
    // ========================================

    async register() {

        if (this.registering) {

            return;

        }

        this.registering = true;

        this.view.setRegistering(true);

        this.view.clearRegistrationMessage();

        let saved = false;

        try {

            const data =
                this.options.readPayload(
                    new FormData(this.registrationForm)
                );

            const result =
                await this.model.create(data);

            saved = true;

            this.registrationForm.reset();

            this.options.afterReset?.();

            this.view.showRegistrationMessage(

                this.options.successMessage(result)

            );

            this.searchForm.reset();

            this.options.syncSearchForm?.();

            await this.searchAfterRegistration();

        } catch (error) {

            const message = saved

                ? "등록은 완료되었으나 화면을 갱신하지 못했습니다."

                : formatError(error);

            this.view.showRegistrationMessage(

                message,

                true

            );

            console.error(
                "[ORBIT-Lab] 등록 처리 오류",
                error
            );

        } finally {

            this.registering = false;

            this.view.setRegistering(false);

        }

    }


    async searchAfterRegistration() {

        this.filters = this.options.readFilters(

            new FormData(this.searchForm)

        );

        await this.load(0);

    }

}