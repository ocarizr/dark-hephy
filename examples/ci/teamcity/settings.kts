import jetbrains.buildServer.configs.kotlin.*
import jetbrains.buildServer.configs.kotlin.buildSteps.script

version = "2025.07"

project {
    buildType {
        id("DarkHephy_StudioValidate")
        name = "Dark Hephy Studio Validation"
        vcs {
            root(DslContext.settingsRoot)
            cleanCheckout = true
        }
        requirements {
            equals("darkhephy.engine", "ue5-win64")
        }
        params {
            select("env.DARKHEPHY_INPUT_STUDIO_RECIPE", "@studio",
                label = "Environment recipe",
                options = listOf("@studio", "@engine.default"))
        }
        steps {
            script {
                name = "Validate assets"
                scriptContent = "darkhephy run studio_validate --out reports/run"
            }
        }
        publishArtifacts = PublishMode.ALWAYS
        artifactRules = "reports/** => validation"
    }
    buildType {
        id("DarkHephy_HarborQa")
        name = "Dark Hephy Harbor QA"
        vcs {
            root(DslContext.settingsRoot)
            cleanCheckout = true
        }
        requirements {
            equals("darkhephy.engine", "ue5-win64")
        }
        params {
            select("env.DARKHEPHY_QA_FLAVOR", "default",
                label = "Harbor Game configuration",
                options = listOf("default", "development", "shipping"))
            text("env.DARKHEPHY_INPUT_QA_BRANCH", "local", label = "Public QA branch slug")
            text("env.DARKHEPHY_QA_BUILD_NUMBER", "1", label = "Public QA build number")
        }
        steps {
            script {
                name = "Qualify Harbor Game content and publish a verified QA ZIP"
                scriptContent = "powershell.exe -NoProfile -NonInteractive -File ./typed-qa/Invoke-HarborQa.ps1"
            }
        }
        publishArtifacts = PublishMode.ALWAYS
        artifactRules = "reports/typed-qa/*.json => harbor-qa\nreports/typed-qa/*.log => harbor-qa"
    }
}
